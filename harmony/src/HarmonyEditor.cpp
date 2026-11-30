#include "HarmonyEditor.h"
#include "ClipWriter.h"

namespace hm
{
    namespace theme = ui::theme;
    using ui::font;
    using ui::monoFont;

    namespace
    {
        void styleTitle (juce::Label& l)
        {
            l.setFont (font (10.5f, true).withExtraKerningFactor (0.08f));
            l.setColour (juce::Label::textColourId, theme::faintText);
        }
    }

    // ======================================================================= Link
    LinkEditor::LinkEditor (HarmonyProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&lnf);
        for (auto* l : { &nameLabel, &roleLabel }) { addAndMakeVisible (l); styleTitle (*l); }
        addAndMakeVisible (nameEdit);
        nameEdit.setText (proc.sourceName(), false);
        nameEdit.setTooltip ("How this track shows up in GrooveVault Harmony");
        nameEdit.onReturnKey = nameEdit.onFocusLost = [this] { proc.setSourceName (nameEdit.getText()); nameEdit.setText (proc.sourceName(), false); };

        addAndMakeVisible (roleBox);
        for (int r = 0; r < (int) SourceRole::Count; ++r)
            roleBox.addItem (roleName ((SourceRole) r), r + 1);
        roleBox.setSelectedId ((int) proc.sourceRole() + 1, juce::dontSendNotification);
        roleBox.onChange = [this] { proc.setSourceRole ((SourceRole) (roleBox.getSelectedId() - 1)); };

        addAndMakeVisible (muteToggle);
        muteToggle.setToggleState (proc.isSourceMuted(), juce::dontSendNotification);
        muteToggle.onClick = [this] { proc.setSourceMuted (muteToggle.getToggleState()); };

        addAndMakeVisible (keys);
        setSize (460, 250);
        startTimerHz (20);
    }

    LinkEditor::~LinkEditor() { setLookAndFeel (nullptr); }

    void LinkEditor::timerCallback()
    {
        keys.lit.clear();
        const auto notes = proc.ownNotes();
        for (int n = 0; n < 128; ++n)
            if (notes[(size_t) n]) keys.lit.push_back ({ n, juce::Colour (proc.sourceColour()) });
        keys.repaint();

        if (! nameEdit.hasKeyboardFocus (true) && nameEdit.getText() != proc.sourceName())
            nameEdit.setText (proc.sourceName(), false);

        linked = proc.getBus().readSources().size();
        if (! proc.getBus().isOpen())
            status = "Can't open the shared link (temp folder not writable?)";
        else if (proc.linkSlot() < 0)
            status = "All 64 link slots are in use";
        else
            status = "Sending to GrooveVault Harmony  -  " + juce::String (linked) + (linked == 1 ? " track" : " tracks") + " linked";
        repaint (0, 0, getWidth(), 60);
    }

    void LinkEditor::paint (juce::Graphics& g)
    {
        g.fillAll (theme::bg);
        auto r = getLocalBounds().reduced (14, 10);
        auto top = r.removeFromTop (44);
        g.setColour (theme::accent);
        g.setFont (font (17.0f, true));
        g.drawText ("HARMONY LINK", top.removeFromTop (22), juce::Justification::centredLeft);
        g.setColour (theme::dimText);
        g.setFont (font (11.5f));
        g.drawText ("RED MEDIA", top.removeFromTop (14).withTrimmedRight (0), juce::Justification::centredLeft);
        g.setColour (proc.linkSlot() >= 0 ? theme::playing : theme::star);
        g.setFont (font (11.5f));
        g.drawText (status, getLocalBounds().reduced (14, 10).removeFromTop (44).removeFromBottom (16), juce::Justification::centredRight);

        g.setColour (theme::dimText);
        g.setFont (font (11.0f));
        g.drawFittedText ("Put this on every instrument track (Ableton: group the instrument with Ctrl+G, then drop this into the rack as a second chain). "
                          "It passes nothing through and makes no sound.",
                          getLocalBounds().reduced (14, 8).removeFromBottom (30), juce::Justification::centredLeft, 2);
    }

    void LinkEditor::resized()
    {
        auto r = getLocalBounds().reduced (14, 10);
        r.removeFromTop (50);
        auto row = r.removeFromTop (24);
        nameLabel.setBounds (row.removeFromLeft (80));
        nameEdit.setBounds (row.removeFromLeft (180));
        row.removeFromLeft (12);
        roleLabel.setBounds (row.removeFromLeft (44));
        roleBox.setBounds (row.removeFromLeft (110));
        r.removeFromTop (6);
        muteToggle.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        keys.setBounds (r.removeFromTop (54));
    }

    // ================================================================ Sources list
    namespace { struct SourceList final : public juce::Component
    {
        explicit SourceList (HarmonyEditor& e) : ed (e) {}
        HarmonyEditor& ed;

        void paint (juce::Graphics& g) override
        {
            const auto c = ed.focus();
            const bool fl = ed.flats (c);
            int y = 0;
            bool any = false;
            for (const auto& s : ed.proc.liveSources())
            {
                any = true;
                auto row = juce::Rectangle<int> (0, y, getWidth(), 40);
                y += 42;
                g.setColour (theme::panel);
                g.fillRoundedRectangle (row.toFloat(), 5.0f);
                g.setColour (juce::Colour (s.colour).withAlpha (s.muted ? 0.3f : 1.0f));
                g.fillRoundedRectangle (row.removeFromLeft (5).toFloat(), 2.0f);
                row.removeFromLeft (8);

                auto top = row.removeFromTop (20);
                g.setColour (s.muted ? theme::dimText : theme::text);
                g.setFont (font (13.0f, true));
                juce::String title = s.name;
                if (s.role != SourceRole::Auto) title << "  (" << roleName (s.role) << ")";
                if (s.muted) title << "  - ignored";
                g.drawText (title, top, juce::Justification::bottomLeft);

                juce::StringArray parts;
                for (int n = 0; n < 128; ++n)
                    if (s.notes[(size_t) n])
                    {
                        juce::String p = noteName (n, fl);
                        if (c.valid) p << " " << degreeLabel (n - c.rootPc, c.el);
                        parts.add (p);
                    }
                g.setColour (theme::dimText);
                g.setFont (font (12.0f));
                g.drawText (parts.isEmpty() ? juce::String ("-") : parts.joinIntoString ("   "), row, juce::Justification::centredLeft);
            }
            if (! any)
            {
                g.setColour (theme::dimText);
                g.setFont (font (12.0f));
                g.drawFittedText ("Nothing linked yet. Add GrooveVault Harmony Link to your instrument tracks.", getLocalBounds().removeFromTop (40),
                                  juce::Justification::topLeft, 3);
            }
        }
        int wantedHeight() const { return juce::jmax (40, ed.proc.liveSources().size() * 42); }
    }; }

    // ==================================================================== Pages
    namespace
    {
        using Page = HarmonyEditor::Page;

        // ------------------------------------------------------------- Feels
        struct FeelsPage final : Page
        {
            explicit FeelsPage (HarmonyEditor& e) : Page (e)
            {
                const auto& lib = feelLibrary();
                for (int i = 0; i < (int) lib.size(); ++i)
                {
                    auto* b = feelButtons.add (new juce::TextButton (lib[(size_t) i].name));
                    b->setClickingTogglesState (false);
                    b->onClick = [this, i] { ed.proc.settings.feel = i; refresh(); };
                    addAndMakeVisible (b);
                }
                addAndMakeVisible (blurb);
                blurb.setFont (font (13.0f));
                addAndMakeVisible (ingredients);
                ingredients.setFont (font (12.0f));
                ingredients.setColour (juce::Label::textColourId, theme::dimText);
                addAndMakeVisible (buildButton);
                buildButton.onClick = [this]
                {
                    const auto& f = feelLibrary()[(size_t) ed.proc.settings.feel];
                    if (auto el = parseSuffix (f.variations.front().suffix)) ed.proc.settings.built = *el;
                    ed.proc.settings.builtTouched = true;
                    ed.proc.settings.spread = (int) f.spread;
                    ed.showTab (HarmonyEditor::tabBuild);
                };
                addAndMakeVisible (grid);
                grid.columns = 3;
                grid.cardHeight = 92;
            }

            void refresh() override
            {
                const int fi = ed.proc.settings.feel;
                const auto& f = feelLibrary()[(size_t) fi];
                for (int i = 0; i < feelButtons.size(); ++i)
                {
                    const auto col = juce::Colour (feelLibrary()[(size_t) i].colour);
                    feelButtons[i]->setColour (juce::TextButton::buttonColourId, i == fi ? col.withAlpha (0.85f) : theme::panelHi);
                    feelButtons[i]->setColour (juce::TextButton::textColourOffId, i == fi ? juce::Colours::black : theme::text);
                }
                const auto c = ed.focus();
                blurb.setText (f.blurb, juce::dontSendNotification);
                juce::StringArray ing;
                for (auto& x : f.ingredients) ing.add (x.option + (x.option == "Root" || x.option == "3rd" || x.option == "5th" || x.option == "7th" ? " in the bass" : ""));
                ingredients.setText ("What makes it " + juce::String (f.name) + ":  " + ing.joinIntoString ("  -  "), juce::dontSendNotification);
                buildButton.setButtonText ("Build my own " + juce::String (f.name) + " chord  >");

                grid.clear();
                if (! c.valid)
                {
                    auto& card = grid.add();
                    card.title = "Play something";
                    card.subtitle = "Variations of the chord you play appear here";
                    card.draggable = false;
                }
                else
                {
                    const auto vars = variationsFor (f, c);
                    for (size_t i = 0; i < vars.size(); ++i)
                    {
                        const auto ch = vars[i];
                        auto& card = grid.add();
                        card.accent = juce::Colour (f.colour);
                        card.title = ed.chordName (ch);
                        card.subtitle = f.variations[i].why;
                        const auto v = voiceChord (ch, (Instrument) ed.proc.settings.instrument, f.spread, ed.proc.settings.octave);
                        card.detail = ed.notesText (v.notes, ch);
                        Chord cmp = c; cmp.el.bassInterval = 0;
                        if (cmp == ch) card.badge = "PLAYING";
                        card.selected = ed.selected == ch;
                        card.setTooltip ("Click to hear it, drag it onto a track for a MIDI clip");
                        card.onClick = [this, ch] { ed.select (ch); };
                        card.onDrag = [this, ch] (juce::Component* src) { ed.dragChord (ch, src); };
                    }
                }
                grid.layout();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (8);
                auto chips = r.removeFromTop (64);
                const int cols = 5, cw = chips.getWidth() / cols;
                for (int i = 0; i < feelButtons.size(); ++i)
                    feelButtons[i]->setBounds (chips.getX() + (i % cols) * cw + 2, chips.getY() + (i / cols) * 32 + 2, cw - 4, 28);
                r.removeFromTop (6);
                blurb.setBounds (r.removeFromTop (20));
                auto row = r.removeFromTop (22);
                buildButton.setBounds (row.removeFromRight (220));
                ingredients.setBounds (row);
                r.removeFromTop (6);
                grid.setBounds (r);
            }

            juce::OwnedArray<juce::TextButton> feelButtons;
            juce::Label blurb, ingredients;
            juce::TextButton buildButton;
            ui::CardGrid grid;
        };

        // ------------------------------------------------------------- Build
        struct BuildPage final : Page
        {
            explicit BuildPage (HarmonyEditor& e) : Page (e)
            {
                addAndMakeVisible (feelBox);
                for (int i = 0; i < (int) feelLibrary().size(); ++i) feelBox.addItem (feelLibrary()[(size_t) i].name, i + 1);
                feelBox.onChange = [this] { ed.proc.settings.feel = feelBox.getSelectedId() - 1; refresh(); };
                addAndMakeVisible (feelLabel);
                styleTitle (feelLabel);
                addAndMakeVisible (startLabel);
                styleTitle (startLabel);

                const auto& opts = elementOptions();
                for (int g = 0; g <= (int) ElementGroup::Bass; ++g)
                {
                    auto* l = groupLabels.add (new juce::Label ({}, juce::String (groupName ((ElementGroup) g)).toUpperCase()));
                    styleTitle (*l);
                    addAndMakeVisible (l);
                }
                for (int i = 0; i < (int) opts.size(); ++i)
                {
                    auto* b = optionButtons.add (new juce::TextButton (opts[(size_t) i].label));
                    b->onClick = [this, i]
                    {
                        auto& s = ed.proc.settings;
                        s.built = applyOption (elementOptions()[(size_t) i], s.built);
                        s.builtTouched = true;
                        Chord c; c.valid = true; c.rootPc = ed.focus().valid ? ed.focus().rootPc : 0; c.el = s.built;
                        ed.select (c);
                    };
                    addAndMakeVisible (b);
                }
                addAndMakeVisible (result);
                result.titleSize = 30.0f;
                result.setTooltip ("Click to hear it, drag it onto a track for a MIDI clip");
                result.onClick = [this] { ed.select (built()); };
                result.onDrag = [this] (juce::Component* src) { ed.dragChord (built(), src); };
                addAndMakeVisible (why);
                why.setFont (font (12.5f));
                why.setColour (juce::Label::textColourId, theme::dimText);
                why.setJustificationType (juce::Justification::topLeft);
            }

            Chord built() const
            {
                Chord c;
                c.valid = true;
                c.rootPc = ed.focus().valid ? ed.focus().rootPc : 0;
                c.el = ed.proc.settings.built;
                return c;
            }

            void refresh() override
            {
                auto& s = ed.proc.settings;
                const auto& f = feelLibrary()[(size_t) s.feel];
                const auto col = juce::Colour (f.colour);
                feelBox.setSelectedId (s.feel + 1, juce::dontSendNotification);

                // Starting points: the feel's own chords.
                startButtons.clear();
                const auto root = ed.focus().valid ? ed.focus().rootPc : 0;
                if (! s.builtTouched && ed.focus().valid) s.built = ed.focus().el;
                if (ed.focus().valid)
                {
                    const auto playing = ed.focus();
                    auto* b = startButtons.add (new juce::TextButton ("Playing: " + ed.chordName (playing)));
                    b->setTooltip ("Start from the chord that's playing now");
                    b->onClick = [this, playing] { ed.proc.settings.built = playing.el; ed.proc.settings.builtTouched = false; ed.select (playing); };
                    addAndMakeVisible (b);
                }
                for (auto& v : f.variations)
                {
                    auto el = parseSuffix (v.suffix);
                    if (! el) continue;
                    Chord c; c.valid = true; c.rootPc = root; c.el = *el;
                    auto* b = startButtons.add (new juce::TextButton (ed.chordName (c)));
                    b->setTooltip (v.why);
                    b->setColour (juce::TextButton::buttonColourId, (s.built == *el) ? col.withAlpha (0.8f) : theme::panelHi);
                    b->setColour (juce::TextButton::textColourOffId, (s.built == *el) ? juce::Colours::black : theme::text);
                    b->onClick = [this, c] { ed.proc.settings.built = c.el; ed.proc.settings.builtTouched = true; ed.select (c); };
                    addAndMakeVisible (b);
                }

                const auto& opts = elementOptions();
                for (int i = 0; i < (int) opts.size(); ++i)
                {
                    const auto& o = opts[(size_t) i];
                    auto* b = optionButtons[i];
                    const bool on = optionIsOn (o, s.built);
                    const bool fits = optionFits (o, s.built);
                    juce::String feelWhy;
                    for (auto& ing : f.ingredients) if (ing.option == o.label) feelWhy = ing.why;
                    b->setColour (juce::TextButton::buttonColourId, on ? col.withAlpha (0.9f) : theme::panelHi);
                    b->setColour (juce::TextButton::textColourOffId, on ? juce::Colours::black : (fits ? theme::text : theme::dimText));
                    b->setColour (juce::ComboBox::outlineColourId, col);
                    b->setAlpha (fits || on ? 1.0f : 0.55f);
                    b->setTooltip (feelWhy.isNotEmpty() ? f.name + std::string (": ") + feelWhy.toStdString() : o.description);
                    b->getProperties().set ("ingredient", feelWhy.isNotEmpty());
                }

                const auto c = built();
                result.title = ed.chordName (c);
                result.accent = col;
                const auto v = voiceChord (c, (Instrument) s.instrument, (Spread) s.spread, s.octave);
                result.subtitle = ed.notesText (v.notes, c);
                result.detail = juce::String (instrumentName ((Instrument) s.instrument)) + ", " + (s.spread == 0 ? "close" : s.spread == 1 ? "open" : "wide") + " voicing";
                result.selected = ed.selected == c;
                result.repaint();

                juce::StringArray lines;
                for (const auto& o : opts)
                {
                    if (o.label.rfind ("No ", 0) == 0 || ! optionIsOn (o, s.built)) continue;
                    if (o.group == ElementGroup::Bass && o.label == "Root") continue;
                    juce::String feelWhy;
                    for (auto& ing : f.ingredients) if (ing.option == o.label) feelWhy = ing.why;
                    lines.add (juce::String (o.label) + ":  " + (feelWhy.isNotEmpty() ? feelWhy : juce::String (o.description)));
                }
                why.setText (lines.joinIntoString ("\n"), juce::dontSendNotification);
                resized();
                repaint();
            }

            void paint (juce::Graphics& g) override
            {
                // Outline the elements that make the chosen feel.
                const auto col = juce::Colour (feelLibrary()[(size_t) ed.proc.settings.feel].colour);
                for (auto* b : optionButtons)
                    if ((bool) b->getProperties()["ingredient"])
                    {
                        g.setColour (col);
                        g.drawRoundedRectangle (b->getBounds().toFloat().expanded (1.5f), 5.0f, 1.6f);
                    }
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (26);
                feelLabel.setBounds (top.removeFromLeft (40));
                feelBox.setBounds (top.removeFromLeft (150));
                top.removeFromLeft (16);
                startLabel.setBounds (top.removeFromLeft (100));
                for (int i = 0; i < startButtons.size(); ++i)
                {
                    const int w = juce::jlimit (48, 150, startButtons[i]->getButtonText().length() * 8 + 20);
                    startButtons[i]->setBounds (top.removeFromLeft (w));
                    top.removeFromLeft (4);
                }
                r.removeFromTop (10);

                auto right = r.removeFromRight (juce::jmax (240, r.getWidth() / 3));
                right.removeFromLeft (10);
                result.setBounds (right.removeFromTop (110));
                right.removeFromTop (6);
                why.setBounds (right);

                const auto& opts = elementOptions();
                for (int g = 0; g <= (int) ElementGroup::Bass; ++g)
                {
                    auto row = r.removeFromTop (30);
                    groupLabels[g]->setBounds (row.removeFromLeft (80));
                    for (int i = 0; i < (int) opts.size(); ++i)
                        if ((int) opts[(size_t) i].group == g)
                        {
                            const auto& lab = opts[(size_t) i].label;
                            const int w = juce::jlimit (44, 120, (int) lab.size() * 8 + 18);
                            optionButtons[i]->setBounds (row.removeFromLeft (w).reduced (2, 2));
                            row.removeFromLeft (2);
                        }
                    r.removeFromTop (6);
                }
            }

            juce::Label feelLabel { {}, "FEEL" }, startLabel { {}, "START FROM" };
            juce::ComboBox feelBox;
            juce::OwnedArray<juce::TextButton> startButtons, optionButtons;
            juce::OwnedArray<juce::Label> groupLabels;
            ui::Card result;
            juce::Label why;
        };

        // ------------------------------------------------------------ Scales
        struct ScalesPage final : Page
        {
            explicit ScalesPage (HarmonyEditor& e) : Page (e)
            {
                for (auto* l : { &keysLabel, &songLabel }) { addAndMakeVisible (l); l->setFont (font (13.0f)); }
                songLabel.setColour (juce::Label::textColourId, theme::dimText);
                addAndMakeVisible (grid);
                grid.columns = 2;
                grid.cardHeight = 82;
            }

            static std::vector<NoteEvent> runEvents (const std::vector<int>& notes)
            {
                std::vector<NoteEvent> ev;
                double t = 0.0;
                for (int n : notes) { ev.push_back ({ t, 0.48, n, 96 }); t += 0.5; }
                for (int i = (int) notes.size() - 2; i >= 0; --i) { ev.push_back ({ t, 0.48, notes[(size_t) i], 88 }); t += 0.5; }
                return ev;
            }

            void refresh() override
            {
                const auto c = ed.focus();
                grid.clear();
                const bool fl = ed.flats (c);

                juce::StringArray homes;
                for (const auto& k : keysContaining (c))
                {
                    const bool kf = keyPrefersFlats (k.keyPc, k.minor);
                    homes.add (juce::String (pcName (k.keyPc, kf)) + (k.minor ? " harmonic minor" : " major") + " (" + juce::String (k.numeral) + ")");
                }
                keysLabel.setText (c.valid ? (ed.chordName (c) + " lives in:  " + (homes.isEmpty() ? juce::String ("no major key - it's a colour chord") : homes.joinIntoString ("   ")))
                                           : juce::String ("Play a chord to see its scales"), juce::dontSendNotification);
                const auto key = ed.proc.songKey();
                songLabel.setText (key.valid && key.confidence > 0.3
                                     ? "Song key (guess from everything played): " + juce::String (pcName (key.keyPc, keyPrefersFlats (key.keyPc, key.minor))) + (key.minor ? " minor" : " major")
                                     : juce::String ("Song key: keep playing and a guess shows up here"), juce::dontSendNotification);

                bool first = true;
                for (const auto& m : scalesForChord (c))
                {
                    auto& card = grid.add();
                    card.title = m.label (fl);
                    card.titleSize = 16.0f;
                    card.subtitle = ed.pcsText (m.pcs(), fl);
                    card.detail = juce::String (m.scale->sound) + (m.fitsEveryNote ? "" : "  (skips some chord notes)");
                    if (first) { card.badge = "CHORD'S OWN KEY"; card.accent = theme::star; }
                    else if (! m.fitsEveryNote) card.accent = theme::dimText;
                    first = false;
                    const auto run = scaleRun (m.pcs(), m.rootPc, (Instrument) ed.proc.settings.instrument, ed.proc.settings.octave);
                    const auto ev = runEvents (run);
                    const double len = std::ceil (ev.size() * 0.5 / ed.proc.beatsPerBar()) * ed.proc.beatsPerBar();
                    const auto name = m.label (fl) + " scale";
                    card.setTooltip ("Click to hear the scale, drag for a MIDI run");
                    card.onClick = [this, ev, len] { ed.auditionEvents (ev, len); };
                    card.onDrag = [this, ev, len, name] (juce::Component* src) { ed.dragEvents (ev, len, name, src); };
                }
                grid.layout();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                keysLabel.setBounds (r.removeFromTop (22));
                songLabel.setBounds (r.removeFromTop (20));
                r.removeFromTop (6);
                grid.setBounds (r);
            }

            juce::Label keysLabel, songLabel;
            ui::CardGrid grid;
        };

        // -------------------------------------------------------- Arpeggios
        struct ArpPage final : Page
        {
            explicit ArpPage (HarmonyEditor& e) : Page (e)
            {
                addAndMakeVisible (title);
                title.setFont (font (14.0f, true));
                addAndMakeVisible (hint);
                hint.setFont (font (12.0f));
                hint.setColour (juce::Label::textColourId, theme::dimText);
                hint.setText ("Pick the instrument in the bottom bar (Bass, Electric/Acoustic Guitar, Keys). Click a pattern to hear it, drag it onto a track.",
                              juce::dontSendNotification);
                addAndMakeVisible (roll);
                addAndMakeVisible (grid);
                grid.columns = 2;
                grid.cardHeight = 64;
            }

            void refresh() override
            {
                const auto inst = (Instrument) ed.proc.settings.instrument;
                const auto fam = familyOf (inst);
                const auto chord = ed.selected.valid ? ed.selected : ed.focus();
                title.setText (juce::String (fam == Family::Bass ? "Bass" : fam == Family::Guitar ? "Guitar" : "Keys") + " patterns on "
                               + (chord.valid ? ed.chordName (chord) : juce::String ("...")) + "  (" + instrumentName (inst) + ")",
                               juce::dontSendNotification);

                const auto& cur = ed.proc.currentPattern();
                const double len = ed.clipBeats();
                roll.events = chord.valid ? ed.proc.eventsFor (chord, cur, len) : std::vector<NoteEvent> {};
                roll.lengthBeats = len;
                roll.beatsPerBar = ed.proc.beatsPerBar();
                roll.repaint();

                grid.clear();
                for (const auto* p : patternsFor (fam))
                {
                    auto& card = grid.add();
                    card.title = p->name;
                    card.titleSize = 15.0f;
                    card.subtitle = p->description;
                    card.selected = p == &cur;
                    card.setTooltip ("Click to use and hear it, drag it onto a track");
                    card.onClick = [this, p, fam]
                    {
                        ed.proc.patternFor (fam) = p->name;
                        const auto ch = ed.selected.valid ? ed.selected : ed.focus();
                        if (ch.valid) ed.auditionEvents (ed.proc.eventsFor (ch, *p, ed.clipBeats()), ed.clipBeats());
                        ed.refreshAll();
                    };
                    card.onDrag = [this, p] (juce::Component* src)
                    {
                        const auto ch = ed.selected.valid ? ed.selected : ed.focus();
                        if (ch.valid) ed.dragChordWith (ch, *p, src);
                    };
                }
                grid.layout();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                title.setBounds (r.removeFromTop (22));
                hint.setBounds (r.removeFromTop (18));
                r.removeFromTop (4);
                roll.setBounds (r.removeFromTop (110));
                r.removeFromTop (8);
                grid.setBounds (r);
            }

            juce::Label title, hint;
            ui::MiniRoll roll;
            ui::CardGrid grid;
        };

        // ------------------------------------------------------------- Next
        // "What comes next": pick a direction, get ranked next chords with a reason each.
        struct NextPage final : Page
        {
            explicit NextPage (HarmonyEditor& e) : Page (e)
            {
                for (int d = 0; d < (int) Direction::Count; ++d)
                {
                    auto* b = dirButtons.add (new juce::TextButton (directionName ((Direction) d)));
                    b->setRadioGroupId (91);
                    b->setClickingTogglesState (true);
                    b->setTooltip (directionHint ((Direction) d));
                    b->onClick = [this, d] { ed.proc.settings.direction = d; refresh(); };
                    addAndMakeVisible (b);
                }
                addAndMakeVisible (hint);
                hint.setFont (font (12.5f));
                hint.setColour (juce::Label::textColourId, theme::dimText);
                addAndMakeVisible (colourToggle);
                colourToggle.setTooltip ("Allow borrowed chords, secondary dominants and other colour from outside the key");
                colourToggle.onClick = [this] { ed.proc.settings.guideColour = colourToggle.getToggleState(); refresh(); };
                addAndMakeVisible (seventhToggle);
                seventhToggle.setTooltip ("Suggest 7th-chord versions (Fmaj7, Dm7...) instead of plain triads");
                seventhToggle.onClick = [this] { ed.proc.settings.guideSevenths = seventhToggle.getToggleState(); refresh(); };
                addAndMakeVisible (grid);
                grid.columns = 4;
                grid.cardHeight = 110;
            }

            void refresh() override
            {
                auto& s = ed.proc.settings;
                for (int d = 0; d < dirButtons.size(); ++d)
                    dirButtons[d]->setToggleState (d == s.direction, juce::dontSendNotification);
                colourToggle.setToggleState (s.guideColour, juce::dontSendNotification);
                seventhToggle.setToggleState (s.guideSevenths, juce::dontSendNotification);
                hint.setText (directionHint ((Direction) s.direction), juce::dontSendNotification);

                grid.clear();
                const auto c = ed.focus();
                if (! c.valid)
                {
                    auto& card = grid.add();
                    card.title = "Play a chord";
                    card.subtitle = "The chords that could come next appear here, ranked by the direction you pick.";
                    card.draggable = false;
                    card.showBar = false;
                    grid.layout();
                    return;
                }
                GuideOptions o;
                o.direction = (Direction) s.direction;
                o.allowColour = s.guideColour;
                o.sevenths = s.guideSevenths;
                o.count = 8;
                std::vector<Chord> recent;
                for (auto& h : ed.proc.tracker().history()) recent.push_back (h.chord);
                const auto list = suggestNext (c, ed.key(), o, recent);
                for (size_t i = 0; i < list.size(); ++i)
                {
                    const auto& sg = list[i];
                    const auto ch = sg.chord;
                    auto& card = grid.add();
                    card.showBar = false;
                    card.title = ed.chordName (ch);
                    card.badge = juce::String::fromUTF8 (sg.roman.c_str());
                    card.subtitle = juce::String::fromUTF8 (sg.why.c_str());
                    card.detail = sg.kind == "In key" ? juce::String (functionName (sg.function)) : juce::String (sg.kind).toLowerCase();
                    card.tension = sg.tension;
                    card.highlighted = i == 0;
                    card.selected = ed.selected == ch;
                    card.setTooltip ("Click to hear the move from " + ed.chordName (c) + ", drag it onto a track for a MIDI clip");
                    card.onClick = [this, c, ch] { ed.select (ch, false); ed.setNextPick (ch); ed.auditionMove (c, ch); };
                    card.onDrag = [this, ch] (juce::Component* src) { ed.dragChord (ch, src); };
                }
                grid.layout();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (8, 6);
                auto row = r.removeFromTop (30);
                const int w = row.getWidth() / juce::jmax (1, dirButtons.size());
                for (auto* b : dirButtons) b->setBounds (row.removeFromLeft (w).reduced (2, 0));
                r.removeFromTop (6);
                auto line = r.removeFromTop (24);
                seventhToggle.setBounds (line.removeFromRight (120));
                line.removeFromRight (8);
                colourToggle.setBounds (line.removeFromRight (150));
                hint.setBounds (line);
                r.removeFromTop (4);
                grid.setBounds (r);
            }

            juce::OwnedArray<juce::TextButton> dirButtons;
            juce::Label hint;
            juce::ToggleButton colourToggle { "Outside the key" }, seventhToggle { "7th chords" };
            ui::CardGrid grid;
        };

        // ----------------------------------------------------------- Tracks
        // Who is playing what, other names for the same notes.
        struct TracksPage final : Page
        {
            explicit TracksPage (HarmonyEditor& e) : Page (e), list (e)
            {
                addAndMakeVisible (title);
                styleTitle (title);
                viewport.setViewedComponent (&list, false);
                viewport.setScrollBarsShown (true, false);
                addAndMakeVisible (viewport);
                addAndMakeVisible (altTitle);
                styleTitle (altTitle);
                addAndMakeVisible (altGrid);
                altGrid.columns = 4;
                altGrid.cardHeight = 46;
                addAndMakeVisible (includeOwn);
                includeOwn.setToggleState (ed.proc.settings.includeThisTrack, juce::dontSendNotification);
                includeOwn.setTooltip ("Count the MIDI coming into this track too (your keyboard, or a clip on this track)");
                includeOwn.onClick = [this] { ed.proc.settings.includeThisTrack = includeOwn.getToggleState(); };
                addAndMakeVisible (help);
                help.setFont (font (12.0f));
                help.setColour (juce::Label::textColourId, theme::faintText);
                help.setJustificationType (juce::Justification::topLeft);
                help.setText ("Add GrooveVault Harmony Link to each instrument track (Ctrl+G to make a rack, then drop the Link in as a second chain). "
                              "Every linked track shows up here with its notes and what each note is in the chord.", juce::dontSendNotification);
            }

            void refresh() override { liveUpdate(); }

            void liveUpdate() override
            {
                list.setSize (viewport.getWidth() - 10, list.wantedHeight());
                list.repaint();
                altGrid.clear();
                for (const auto& a : ed.proc.liveDetection().alternatives)
                {
                    auto& card = altGrid.add();
                    card.title = ed.chordName (a);
                    card.titleSize = 15.0f;
                    card.showBar = false;
                    card.setTooltip ("Same notes, another name. Click to hold it and explore it this way.");
                    card.onClick = [this, a] { ed.proc.pin (a); ed.select (a); };
                    card.onDrag = [this, a] (juce::Component* src) { ed.dragChord (a, src); };
                }
                altGrid.layout();
                altTitle.setVisible (altGrid.size() > 0);
                const bool showHelp = ed.proc.liveSources().size() <= 1;   // only "This track": nothing linked yet
                if (showHelp != help.isVisible()) { help.setVisible (showHelp); resized(); }
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10, 6);
                title.setBounds (r.removeFromTop (20));
                auto bottom = r.removeFromBottom (24);
                includeOwn.setBounds (bottom.removeFromLeft (260));
                r.removeFromBottom (6);
                auto alt = r.removeFromBottom (74);
                altTitle.setBounds (alt.removeFromTop (20));
                altGrid.setBounds (alt);
                r.removeFromBottom (6);
                help.setBounds (r.removeFromBottom (40));
                if (! help.isVisible()) r.setBottom (help.getBottom());
                viewport.setBounds (r);
                liveUpdate();
            }

            juce::Label title { {}, "Everything playing" }, altTitle { {}, "Also reads as" }, help;
            SourceList list;
            juce::Viewport viewport;
            ui::CardGrid altGrid;
            juce::ToggleButton includeOwn { "Include this track's own MIDI" };
        };
    }

    // ==================================================================== Editor
    namespace
    {
        constexpr int headerH = 56, sideW = 272, pad = 14;
    }

    HarmonyEditor::HarmonyEditor (HarmonyProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&lnf);

        addAndMakeVisible (holdButton);
        holdButton.setClickingTogglesState (false);
        holdButton.setTooltip ("Freeze the chord so you can explore it while the song keeps going");
        holdButton.onClick = [this]
        {
            if (proc.isPinned()) proc.unpin();
            else if (proc.focusChord().valid) proc.pin (proc.focusChord());
            refreshAll();
        };

        addAndMakeVisible (keyClick);
        keyClick.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        keyClick.setTooltip ("Click to set the key yourself, or let it follow what you play");
        keyClick.onClick = [this] { showKeyMenu(); };

        addAndMakeVisible (strip);
        strip.setTooltip ("Click a chord to hold it, drag it out as MIDI");
        strip.onClick = [this] (int i)
        {
            const auto& h = proc.tracker().history();
            if (i >= 0 && i < (int) h.size()) { proc.pin (h[(size_t) i].chord); select (h[(size_t) i].chord); }
            else if (i == -1 && nextPick.valid) auditionMove (focus(), nextPick);
            else if (i == -1) showTab (tabNext);
        };
        strip.onDrag = [this] (int i, juce::Component* src)
        {
            const auto& h = proc.tracker().history();
            if (i >= 0 && i < (int) h.size()) dragChord (h[(size_t) i].chord, src);
            else if (i == -1 && nextPick.valid) dragChord (nextPick, src);
        };
        addAndMakeVisible (clearButton);
        clearButton.setTooltip ("Forget the chords played so far");
        clearButton.onClick = [this] { proc.tracker().clear(); nextPick = {}; refreshAll(); };

        const char* tabNames[] = { "Next", "Feels", "Build", "Scales", "Patterns", "Tracks" };
        const char* tabTips[] = { "What could come next, steered by the direction you pick",
                                  "Variations of this chord with different feels",
                                  "Choose the elements of the chord yourself",
                                  "The chord's own key and every scale that fits",
                                  "Arpeggios, strums and bass lines for the chord",
                                  "Which track plays which note" };
        for (int i = 0; i < numTabs; ++i)
        {
            auto* b = tabButtons.add (new juce::TextButton (tabNames[i]));
            b->setRadioGroupId (77);
            b->setClickingTogglesState (true);
            b->setTooltip (tabTips[i]);
            b->onClick = [this, i] { showTab (i); };
            addAndMakeVisible (b);
        }
        pages.add (new NextPage (*this));
        pages.add (new FeelsPage (*this));
        pages.add (new BuildPage (*this));
        pages.add (new ScalesPage (*this));
        pages.add (new ArpPage (*this));
        pages.add (new TracksPage (*this));
        for (auto* pg : pages) addChildComponent (pg);

        addAndMakeVisible (keys);

        // Right column
        addAndMakeVisible (fret);
        for (int i = 0; i < numInstruments; ++i) instBox.addItem (instrumentName ((Instrument) i), i + 1);
        spreadBox.addItemList ({ "Close", "Open", "Wide" }, 1);
        for (int o = -2; o <= 2; ++o) octBox.addItem (o == 0 ? juce::String ("0") : (o > 0 ? "+" : "") + juce::String (o), o + 3);
        barsBox.addItem ("1 bar", 1); barsBox.addItem ("2 bars", 2); barsBox.addItem ("4 bars", 4); barsBox.addItem ("8 bars", 8);
        rangeBox.addItem ("Last 4 chords", 4); rangeBox.addItem ("Last 8 chords", 8); rangeBox.addItem ("Last 16 chords", 16); rangeBox.addItem ("All chords", 64);
        lengthBox.addItemList ({ "As played", "1 bar each", "2 bars each", "Half bar each" }, 1);
        for (auto* b : { &instBox, &spreadBox, &octBox, &barsBox, &patBox, &rangeBox, &lengthBox }) addAndMakeVisible (b);
        instBox.setTooltip ("Who plays it: sets the register and the shape (real guitar grips, bass range...)");
        spreadBox.setTooltip ("Keys and pads: Close, Open (drop-2) or Wide");
        patBox.setTooltip ("Rhythm or arpeggio for the clip you drag");

        instBox.onChange = [this] { proc.settings.instrument = instBox.getSelectedId() - 1; rebuildPatternBox(); refreshAll(); };
        spreadBox.onChange = [this] { proc.settings.spread = spreadBox.getSelectedId() - 1; refreshAll(); };
        octBox.onChange = [this] { proc.settings.octave = octBox.getSelectedId() - 3; refreshAll(); };
        barsBox.onChange = [this] { proc.settings.bars = barsBox.getSelectedId(); refreshAll(); };
        patBox.onChange = [this]
        {
            if (patBox.getSelectedId() <= 0) return;
            proc.patternFor (familyOf ((Instrument) proc.settings.instrument)) = patBox.getText();
            refreshAll();
        };
        rangeBox.onChange = [this] { proc.settings.progRange = rangeBox.getSelectedId(); };
        lengthBox.onChange = [this] { proc.settings.progLength = lengthBox.getSelectedId(); };

        addAndMakeVisible (playButton);
        playButton.onClick = [this] { if (selected.valid) auditionChord (selected); };
        addAndMakeVisible (stopButton);
        stopButton.onClick = [this] { proc.stopPreview(); };
        addAndMakeVisible (playProgButton);
        playProgButton.setTooltip ("Hear the progression with the current instrument and rhythm");
        playProgButton.onClick = [this] { const auto [ev, len] = progressionClip (true); if (! ev.empty()) auditionEvents (ev, len); };
        addAndMakeVisible (synthToggle);
        synthToggle.setToggleState (proc.settings.previewSynth, juce::dontSendNotification);
        synthToggle.setTooltip ("Hear previews on the built-in sound. Previews also go to MIDI out, so any instrument can play them.");
        synthToggle.onClick = [this] { proc.settings.previewSynth = synthToggle.getToggleState(); };

        dragButton = std::make_unique<ui::DragButton> ("Drag chord");
        dragButton->disabledHint = "play or pick a chord";
        dragButton->onDrag = [this] (juce::Component* src) { if (selected.valid) dragChord (selected, src); };
        addAndMakeVisible (*dragButton);
        dragProgButton = std::make_unique<ui::DragButton> ("Drag progression", false);
        dragProgButton->disabledHint = "play some chords first";
        dragProgButton->subtitle = "voice-led, with your pick on the end";
        dragProgButton->onDrag = [this] (juce::Component* src)
        {
            const auto [ev, len] = progressionClip (true);
            if (ev.empty()) return;
            juce::StringArray names;
            for (auto& t : progressionChords (true)) names.add (chordName (t.chord));
            dragEvents (ev, len, "Progression " + names.joinIntoString ("-"), src);
        };
        addAndMakeVisible (*dragProgButton);

        instBox.setSelectedId (proc.settings.instrument + 1, juce::dontSendNotification);
        spreadBox.setSelectedId (proc.settings.spread + 1, juce::dontSendNotification);
        octBox.setSelectedId (proc.settings.octave + 3, juce::dontSendNotification);
        barsBox.setSelectedId (proc.settings.bars, juce::dontSendNotification);
        rangeBox.setSelectedId (proc.settings.progRange == 0 ? 64 : proc.settings.progRange, juce::dontSendNotification);
        if (rangeBox.getSelectedId() == 0) rangeBox.setSelectedId (8, juce::dontSendNotification);
        lengthBox.setSelectedId (proc.settings.progLength, juce::dontSendNotification);
        rebuildPatternBox();

        selected = proc.focusChord();
        setResizable (true, true);
        setResizeLimits (1000, 680, 2000, 1400);
        setSize (1120, 760);
        showTab (juce::jlimit (0, (int) numTabs - 1, proc.settings.tab));
        startTimerHz (15);
    }

    HarmonyEditor::~HarmonyEditor()
    {
        stopTimer();
        setLookAndFeel (nullptr);
    }

    bool HarmonyEditor::flats (const Chord& c) const
    {
        return c.valid && keyPrefersFlats (c.rootPc, c.el.hasMinorThird());
    }

    bool HarmonyEditor::nameFlats (const Chord& c) const
    {
        if (! c.valid) return false;
        const auto k = key();
        if (keyPrefersFlats (k.tonicPc, k.minor)) return true;
        switch (wrapPc (c.rootPc - k.tonicPc))
        {
            case 1: case 3: case 8: case 10: return true;    // bII bIII bVI bVII: Db Eb Ab Bb in C
            case 6: return false;                            // #IV: F# in C
            default: return flats (c);
        }
    }

    juce::String HarmonyEditor::chordName (const Chord& c) const
    {
        return c.valid ? juce::String (c.name (nameFlats (c))) : juce::String ("-");
    }

    juce::String HarmonyEditor::roman (const Chord& c) const
    {
        return c.valid ? juce::String::fromUTF8 (romanNumeral (c, key()).c_str()) : juce::String();
    }

    juce::String HarmonyEditor::notesText (const std::vector<int>& notes, const Chord& c) const
    {
        juce::StringArray names, degrees;
        for (int n : notes)
        {
            names.add (noteName (n, flats (c)));
            degrees.add (degreeLabel (n - c.rootPc, c.el));
        }
        return names.joinIntoString (" ") + "    " + degrees.joinIntoString (" ");
    }

    juce::String HarmonyEditor::pcsText (const std::vector<int>& pcs, bool fl) const
    {
        juce::StringArray s;
        for (int pc : pcs) s.add (pcName (pc, fl));
        return s.joinIntoString ("  ");
    }

    void HarmonyEditor::rebuildPatternBox()
    {
        patBox.clear (juce::dontSendNotification);
        const auto fam = familyOf ((Instrument) proc.settings.instrument);
        int id = 1, sel = 1;
        for (const auto* p : patternsFor (fam))
        {
            patBox.addItem (p->name, id);
            if (proc.patternFor (fam) == p->name) sel = id;
            ++id;
        }
        patBox.setSelectedId (sel, juce::dontSendNotification);
    }

    void HarmonyEditor::showTab (int t)
    {
        currentTab = juce::jlimit (0, pages.size() - 1, t);
        proc.settings.tab = currentTab;
        for (int i = 0; i < pages.size(); ++i)
        {
            pages[i]->setVisible (i == currentTab);
            tabButtons[i]->setToggleState (i == currentTab, juce::dontSendNotification);
        }
        pages[currentTab]->refresh();
    }

    void HarmonyEditor::showKeyMenu()
    {
        juce::PopupMenu m, majors, minors;
        m.addItem (1, "Detect from what I play", true, proc.settings.keyMode < 0);
        for (int pc = 0; pc < 12; ++pc)
        {
            const Key km { pc, false }, kn { pc, true };
            majors.addItem (100 + pc, km.name(), true, proc.settings.keyMode == pc);
            minors.addItem (112 + pc, kn.name(), true, proc.settings.keyMode == pc + 12);
        }
        m.addSeparator();
        m.addSubMenu ("Major keys", majors);
        m.addSubMenu ("Minor keys", minors);
        const auto cur = key();
        m.addSeparator();
        m.addItem (2, "Lock to " + juce::String (cur.name()), proc.settings.keyMode < 0);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&keyClick), [this, cur] (int r)
        {
            if (r == 0) return;
            if (r == 1) proc.settings.keyMode = -1;
            else if (r == 2) proc.settings.keyMode = cur.tonicPc + (cur.minor ? 12 : 0);
            else if (r >= 100) proc.settings.keyMode = r - 100;
            refreshAll();
        });
    }

    void HarmonyEditor::select (const Chord& c, bool audition)
    {
        selected = c;
        selectionFollowsLive = false;
        if (audition) auditionChord (c);
        refreshAll();
    }

    void HarmonyEditor::auditionChord (const Chord& c)
    {
        auditionEvents (proc.eventsFor (c, proc.currentPattern(), clipBeats()), clipBeats());
    }

    void HarmonyEditor::auditionMove (const Chord& from, const Chord& to)
    {
        if (! to.valid) return;
        const double bar = proc.beatsPerBar();
        std::vector<TimedChord> ch;
        if (from.valid) ch.push_back ({ from, bar });
        ch.push_back ({ to, bar });
        const auto& s = proc.settings;
        auditionEvents (renderProgression (proc.currentPattern(), ch, (Instrument) s.instrument, (Spread) s.spread, s.octave, bar),
                        bar * (double) ch.size());
    }

    void HarmonyEditor::auditionEvents (const std::vector<NoteEvent>& e, double len)
    {
        proc.preview (e, len);
    }

    void HarmonyEditor::dragChord (const Chord& c, juce::Component* src)
    {
        dragChordWith (c, proc.currentPattern(), src);
    }

    void HarmonyEditor::dragChordWith (const Chord& c, const PatternDef& p, juce::Component* src)
    {
        const auto len = clipBeats();
        juce::String nm = chordName (c) + " " + instrumentName ((Instrument) proc.settings.instrument);
        if (juce::String (p.name) != "Block chord") nm << " " << p.name;
        dragEvents (proc.eventsFor (c, p, len), len, nm, src);
    }

    void HarmonyEditor::dragEvents (const std::vector<NoteEvent>& e, double len, const juce::String& name, juce::Component* src)
    {
        const auto& h = proc.host();
        const auto f = ClipWriter::writeTemp (e, len, h.bpm.load(), h.num.load(), h.den.load(), name);
        if (f == juce::File()) return;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, src);
    }

    std::vector<TimedChord> HarmonyEditor::progressionChords (bool withNextPick) const
    {
        const auto& h = proc.tracker().history();
        const int want = proc.settings.progRange <= 0 ? 1000 : proc.settings.progRange;
        const size_t start = h.size() > (size_t) want ? h.size() - (size_t) want : 0;
        const double bar = proc.beatsPerBar();
        const auto& hi = proc.host();
        std::vector<TimedChord> out;
        for (size_t i = start; i < h.size(); ++i)
        {
            double len = bar;
            switch (proc.settings.progLength)
            {
                case 1:
                {
                    const double played = proc.tracker().lengthOf (i, juce::Time::currentTimeMillis(), hi.ppq.load(), hi.playing.load(), hi.bpm.load());
                    len = juce::jlimit (0.5, bar * 8, std::round (played * 2.0) / 2.0);   // snap to 8th notes
                    if (i + 1 == h.size()) len = juce::jmax (len, bar);
                    break;
                }
                case 3: len = bar * 2; break;
                case 4: len = bar / 2; break;
                default: break;
            }
            out.push_back ({ h[i].chord, len });
        }
        if (withNextPick && nextPick.valid && ! out.empty() && ! (out.back().chord == nextPick))
            out.push_back ({ nextPick, proc.settings.progLength == 4 ? bar / 2 : (proc.settings.progLength == 3 ? bar * 2 : bar) });
        return out;
    }

    std::pair<std::vector<NoteEvent>, double> HarmonyEditor::progressionClip (bool withNextPick) const
    {
        const auto ch = progressionChords (withNextPick);
        if (ch.empty()) return {};
        const auto& s = proc.settings;
        double total = 0;
        for (auto& t : ch) total += t.lengthBeats;
        const double bar = proc.beatsPerBar();
        total = std::ceil (total / bar - 1e-6) * bar;
        return { renderProgression (proc.currentPattern(), ch, (Instrument) s.instrument, (Spread) s.spread, s.octave, bar), total };
    }

    // ------------------------------------------------------------ refreshing
    void HarmonyEditor::refreshNow()
    {
        const auto& d = proc.liveDetection();
        const auto c = proc.focusChord();
        const auto k = key();
        nowLive = d.heard != 0 && ! proc.isPinned();
        nowMode = proc.isPinned() ? "HELD" : (d.heard != 0 ? "LIVE" : (c.valid ? "LAST HEARD" : ""));
        holdButton.setButtonText (proc.isPinned() ? "Release" : "Hold");
        holdButton.setToggleState (proc.isPinned(), juce::dontSendNotification);

        nowTones.clear();
        nowExtras.clear();
        if (c.valid)
        {
            nowName = chordName (c);
            if (! proc.isPinned() && d.singleNote && d.chord.valid) nowName = juce::String (pcName (d.chord.rootPc, flats (d.chord))) + " note";
            nowRole = roman (c) + " of " + juce::String (k.name()) + "  \xc2\xb7  " + functionName (functionOf (c, k));
            nowRole = juce::String::fromUTF8 (nowRole.toRawUTF8());
            for (int pc : c.pcs())
                nowTones.push_back ({ pcName (pc, flats (c)), degreeLabel (pc - c.rootPc, c.el) });
            if (! proc.isPinned() && d.extras != 0)
            {
                juce::StringArray ex;
                for (int pc = 0; pc < 12; ++pc)
                    if (d.extras & (1u << pc)) ex.add (juce::String (pcName (pc, flats (c))) + " (" + degreeLabel (pc - c.rootPc, c.el) + ")");
                nowExtras = "Also playing: " + ex.joinIntoString ("  ");
            }
            else
            {
                const auto feels = feelsOf (c);
                if (! feels.empty())
                {
                    juce::StringArray fn;
                    for (int f : feels) fn.add (feelLibrary()[(size_t) f].name);
                    nowExtras = "Feels: " + fn.joinIntoString (", ");
                }
            }
        }
        else
        {
            nowName = "-";
            nowRole = "Play a chord on any linked track";
        }

        const auto g = proc.songKey();
        keyName = k.name();
        if (proc.settings.keyMode >= 0) { keySub = "Set by you. Click to change"; keyConfidence = 1.0; }
        else if (g.valid && g.confidence > 0.3) { keySub = "Detected from what you've played"; keyConfidence = g.confidence; }
        else { keySub = c.valid ? "Listening... using the chord's key" : "Listening..."; keyConfidence = 0.0; }
        repaint (nowCard.getUnion (keyCard).expanded (2));
        repaint (headerArea);
    }

    void HarmonyEditor::refreshStrip()
    {
        const auto& h = proc.tracker().history();
        strip.chips.clear();
        const auto f = focus();
        for (size_t i = 0; i < h.size(); ++i)
        {
            ui::ProgressionStrip::Chip chip;
            chip.name = chordName (h[i].chord);
            chip.roman = roman (h[i].chord);
            chip.current = (i + 1 == h.size() && ! proc.isPinned()) || (proc.isPinned() && h[i].chord == f);
            strip.chips.push_back (chip);
        }
        strip.nextName = nextPick.valid ? chordName (nextPick) : juce::String();
        strip.nextRoman = nextPick.valid ? roman (nextPick) : juce::String();
        strip.repaint();
        dragProgButton->setEnabledState (! h.empty());
        clearButton.setEnabled (! h.empty());
    }

    void HarmonyEditor::refreshKeys()
    {
        keys.lit.clear();
        for (const auto& s : proc.liveSources())
        {
            if (s.muted) continue;
            for (int n = 0; n < 128; ++n)
                if (s.notes[(size_t) n]) keys.lit.push_back ({ n, juce::Colour (s.colour) });
        }
        const auto& st = proc.settings;
        keys.ghost = selected.valid ? voiceChord (selected, (Instrument) st.instrument, (Spread) st.spread, st.octave).notes : std::vector<int>();
        keys.repaint();
    }

    void HarmonyEditor::refreshSide()
    {
        const auto& s = proc.settings;
        const auto v = voiceChord (selected, (Instrument) s.instrument, (Spread) s.spread, s.octave);
        selName = chordName (selected);
        selRoman = roman (selected);
        selNotes = selected.valid ? notesText (v.notes, selected) : juce::String ("Play or pick a chord");
        fret.voicing = v;
        fret.setVisible (v.isGuitar);
        fret.repaint();
        dragButton->setEnabledState (selected.valid);
        spreadBox.setEnabled (familyOf ((Instrument) s.instrument) == Family::Keys);
        repaint (selArea);
    }

    void HarmonyEditor::refreshAll()
    {
        refreshNow();
        refreshStrip();
        refreshKeys();
        refreshSide();
        pages[currentTab]->refresh();
    }

    void HarmonyEditor::timerCallback()
    {
        const auto focusNow = proc.focusChord();
        const auto fname = chordName (focusNow) + (proc.isPinned() ? "*" : "");
        const size_t hs = proc.tracker().history().size();

        if (fname != lastFocusName || proc.isPinned() != lastPinned || hs != lastHistorySize)
        {
            // A new chord: everything is rebuilt around it, and the selection follows.
            const bool chordChanged = fname != lastFocusName || proc.isPinned() != lastPinned;
            lastPinned = proc.isPinned();
            lastHistorySize = hs;
            if (chordChanged)
            {
                selected = focusNow;
                selectionFollowsLive = true;
                if (nextPick.valid && focusNow == nextPick) nextPick = {};   // you played it
            }
            refreshAll();
            lastFocusName = fname;
            lastVersion = proc.getUiVersion();
            return;
        }
        if (proc.getUiVersion() != lastVersion)
        {
            lastVersion = proc.getUiVersion();
            refreshNow();
            refreshKeys();
            pages[currentTab]->liveUpdate();
        }
    }

    // ---------------------------------------------------------------- paint
    namespace
    {
        void drawCard (juce::Graphics& g, juce::Rectangle<int> r)
        {
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r.toFloat(), 10.0f);
            g.setColour (theme::outline);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        }

        void drawLogo (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (theme::brand);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (juce::Colours::white);
            const float bw = r.getWidth() * 0.13f, gap = r.getWidth() * 0.09f;
            const float heights[] = { 0.38f, 0.62f, 0.48f };
            float x = r.getCentreX() - (3 * bw + 2 * gap) / 2;
            for (float h : heights)
            {
                const float hh = r.getHeight() * h;
                g.fillRoundedRectangle (x, r.getCentreY() + r.getHeight() * 0.28f - hh, bw, hh, 1.0f);
                x += bw + gap;
            }
        }
    }

    void HarmonyEditor::paint (juce::Graphics& g)
    {
        g.fillAll (theme::bg);

        // Header
        g.setColour (theme::panel);
        g.fillRect (headerArea);
        g.setColour (theme::outline);
        g.drawHorizontalLine (headerArea.getBottom() - 1, 0.0f, (float) getWidth());
        {
            auto h = headerArea.reduced (pad, 0);
            drawLogo (g, h.removeFromLeft (28).withSizeKeepingCentre (28, 28).toFloat());
            h.removeFromLeft (10);
            auto words = h.removeFromLeft (190).withSizeKeepingCentre (190, 34);
            g.setColour (theme::faintText);
            g.setFont (font (9.5f, true).withExtraKerningFactor (0.18f));
            g.drawText ("RED MEDIA", words.removeFromTop (13), juce::Justification::centredLeft);
            g.setColour (theme::text);
            g.setFont (font (16.0f, true));
            g.drawText ("Harmony", words, juce::Justification::centredLeft);
            const float hw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "Harmony ");
            g.setColour (theme::accent);
            g.setFont (font (16.0f));
            g.drawText ("helper", words.withTrimmedLeft ((int) hw), juce::Justification::centredLeft);

            // Host chip
            const auto& hi = proc.host();
            auto chip = h.removeFromLeft (300).withSizeKeepingCentre (300, 28).toFloat();
            g.setColour (theme::panelHi);
            g.fillRoundedRectangle (chip, 14.0f);
            g.setColour (theme::outline);
            g.drawRoundedRectangle (chip.reduced (0.5f), 14.0f, 1.0f);
            auto cr = chip.reduced (12.0f, 0.0f);
            const bool playing = hi.playing.load();
            g.setColour (playing ? theme::playing : theme::faintText);
            g.fillEllipse (cr.removeFromLeft (8.0f).withSizeKeepingCentre (7.0f, 7.0f));
            cr.removeFromLeft (6.0f);
            g.setColour (theme::text);
            g.setFont (font (12.0f, true));
            g.drawText (playing ? "Playing" : "Stopped", cr.removeFromLeft (60.0f), juce::Justification::centredLeft);
            g.setFont (monoFont (12.0f));
            g.setColour (theme::dimText);
            g.drawText (juce::String (hi.bpm.load(), 0) + " BPM", cr.removeFromLeft (76.0f), juce::Justification::centredLeft);
            g.drawText (juce::String (hi.num.load()) + "/" + juce::String (hi.den.load()), cr.removeFromLeft (40.0f), juce::Justification::centredLeft);
            const int linked = proc.getBus().readSources().size();
            g.setFont (font (12.0f));
            g.setColour (linked > 0 ? theme::dimText : theme::star);
            g.drawText (proc.getBus().isOpen() ? juce::String (linked) + (linked == 1 ? " track" : " tracks") : juce::String ("no link"),
                        cr, juce::Justification::centredRight);
        }

        // Hearing now
        drawCard (g, nowCard);
        {
            auto r = nowCard.reduced (16, 12);
            auto top = r.removeFromTop (16);
            ui::drawSectionLabel (g, "Hearing now", top);
            if (nowMode.isNotEmpty())
            {
                const auto col = nowMode == "LIVE" ? theme::playing : (nowMode == "HELD" ? theme::star : theme::faintText);
                g.setFont (font (10.0f, true));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), nowMode) + 16.0f;
                auto b = juce::Rectangle<float> ((float) top.getX() + 96.0f, (float) top.getY(), w, 16.0f);
                g.setColour (col.withAlpha (0.16f));
                g.fillRoundedRectangle (b, 8.0f);
                g.setColour (col);
                g.drawText (nowMode, b, juce::Justification::centred);
            }
            r.removeFromTop (2);
            auto line = r.removeFromTop (50);
            g.setColour (nowLive || proc.isPinned() ? theme::text : theme::dimText);
            g.setFont (font (44.0f, true));
            const float nw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), nowName);
            g.drawText (nowName, line, juce::Justification::centredLeft);
            g.setColour (theme::dimText);
            g.setFont (font (17.0f));
            g.drawFittedText (nowRole, line.withTrimmedLeft ((int) nw + 14).withTrimmedRight (90), juce::Justification::centredLeft, 1);

            r.removeFromTop (4);
            auto tones = r.removeFromTop (24).toFloat();
            for (auto& [n, deg] : nowTones)
            {
                const auto t = n + " " + deg;
                g.setFont (monoFont (12.0f));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 18.0f;
                if (w > tones.getWidth()) break;
                auto b = tones.removeFromLeft (w);
                tones.removeFromLeft (6.0f);
                g.setColour (theme::accentDim);
                g.fillRoundedRectangle (b, 12.0f);
                g.setColour (theme::accent);
                g.drawText (t, b, juce::Justification::centred);
            }
            if (nowExtras.isNotEmpty())
            {
                g.setColour (theme::faintText);
                g.setFont (font (12.0f));
                r.removeFromTop (4);
                g.drawFittedText (nowExtras, r.removeFromTop (18), juce::Justification::centredLeft, 1);
            }
        }

        // Song key
        drawCard (g, keyCard);
        {
            auto r = keyCard.reduced (16, 12);
            ui::drawSectionLabel (g, "Song key", r.removeFromTop (16));
            g.setColour (theme::faintText);
            g.setFont (font (10.5f));
            g.drawText (proc.settings.keyMode >= 0 ? "MANUAL" : "AUTO", keyCard.reduced (16, 12).removeFromTop (16), juce::Justification::centredRight);
            r.removeFromTop (4);
            g.setColour (theme::text);
            g.setFont (font (24.0f, true));
            g.drawText (keyName, r.removeFromTop (32), juce::Justification::centredLeft);
            g.setColour (theme::dimText);
            g.setFont (font (12.0f));
            g.drawFittedText (keySub, r.removeFromTop (18), juce::Justification::centredLeft, 1);
            r.removeFromTop (8);
            ui::drawMeter (g, r.removeFromTop (8).withWidth (110).toFloat(), keyConfidence);
        }

        // Section labels
        ui::drawSectionLabel (g, "Progression", stripArea.withHeight (18).translated (0, -22));

        // Right column
        g.setColour (theme::panel);
        g.fillRect (sideArea);
        g.setColour (theme::outline);
        g.drawVerticalLine (sideArea.getX(), (float) sideArea.getY(), (float) sideArea.getBottom());
        {
            auto r = selArea;
            if (fret.isVisible()) r.setRight (fret.getX() - 8);
            ui::drawSectionLabel (g, "Selected", r.removeFromTop (16));
            r.removeFromTop (2);
            auto line = r.removeFromTop (34);
            g.setColour (theme::text);
            g.setFont (font (26.0f, true));
            g.drawText (selName, line, juce::Justification::centredLeft);
            g.setColour (theme::accent);
            g.setFont (monoFont (13.0f, true));
            g.drawText (selRoman, line, juce::Justification::centredRight);
            g.setColour (theme::faintText);
            g.setFont (monoFont (11.0f));
            g.drawFittedText (selNotes, r.removeFromTop (30), juce::Justification::topLeft, 2);
        }

        auto labelFor = [&] (juce::Component& c, const juce::String& t)
        {
            g.setColour (theme::faintText);
            g.setFont (font (11.0f));
            g.drawText (t, c.getBounds().withX (sideArea.getX() + pad).withWidth (78), juce::Justification::centredLeft);
        };
        labelFor (instBox, "Instrument");
        labelFor (spreadBox, "Voicing");
        labelFor (octBox, "Octave");
        labelFor (barsBox, "Length");
        labelFor (patBox, "Rhythm");
        labelFor (rangeBox, "Chords");
        labelFor (lengthBox, "Lengths");
        ui::drawSectionLabel (g, "Progression clip", rangeBox.getBounds().withY (rangeBox.getY() - 24).withHeight (18).withX (sideArea.getX() + pad));
        g.setColour (theme::outline);
        g.drawHorizontalLine (rangeBox.getY() - 32, (float) sideArea.getX() + pad, (float) sideArea.getRight() - pad);
    }

    void HarmonyEditor::resized()
    {
        auto r = getLocalBounds();
        headerArea = r.removeFromTop (headerH);
        {
            auto h = headerArea.reduced (pad, 0);
            holdButton.setBounds (h.removeFromRight (90).withSizeKeepingCentre (90, 30));
        }

        // Right column
        sideArea = r.removeFromRight (sideW);
        {
            auto s = sideArea.reduced (pad, pad);
            selArea = s.removeFromTop (84);
            fret.setBounds (s.getRight() - 80, selArea.getY() + 6, 80, 78);
            s.removeFromTop (8);
            auto row = [&] (juce::Component& c) { auto rr = s.removeFromTop (28); c.setBounds (rr.withTrimmedLeft (80)); s.removeFromTop (6); };
            row (instBox); row (spreadBox); row (octBox); row (barsBox); row (patBox);
            auto prow = s.removeFromTop (30);
            playButton.setBounds (prow.removeFromLeft (prow.getWidth() / 2 - 3));
            prow.removeFromLeft (6);
            stopButton.setBounds (prow);
            s.removeFromTop (6);
            synthToggle.setBounds (s.removeFromTop (24));
            s.removeFromTop (8);
            dragButton->setBounds (s.removeFromTop (54));

            // Progression clip at the bottom of the column
            auto bottom = s.removeFromBottom (54 + 6 + 28 + 6 + 28 + 6 + 30);
            dragProgButton->setBounds (bottom.removeFromBottom (54));
            bottom.removeFromBottom (6);
            auto pr = bottom.removeFromBottom (30);
            playProgButton.setBounds (pr.removeFromRight (80));
            bottom.removeFromBottom (6);
            lengthBox.setBounds (bottom.removeFromBottom (28).withTrimmedLeft (80));
            bottom.removeFromBottom (6);
            rangeBox.setBounds (bottom.removeFromBottom (28).withTrimmedLeft (80));
        }

        // Main column
        auto m = r.reduced (pad, pad);
        auto top = m.removeFromTop (146);
        keyCard = top.removeFromRight (230);
        top.removeFromRight (10);
        nowCard = top;
        keyClick.setBounds (keyCard);
        m.removeFromTop (28);
        auto stripRow = m.removeFromTop (52);
        clearButton.setBounds (stripRow.getRight() - 56, stripRow.getY() - 26, 56, 22);
        stripArea = stripRow;
        strip.setBounds (stripArea);

        m.removeFromTop (12);
        keys.setBounds (m.removeFromBottom (70));
        m.removeFromBottom (10);
        auto tabs = m.removeFromTop (32);
        const int tw = tabs.getWidth() / juce::jmax (1, tabButtons.size());
        for (auto* b : tabButtons) b->setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
        m.removeFromTop (4);
        for (auto* p : pages) p->setBounds (m);
    }
}
