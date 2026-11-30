#include "HarmonyEditor.h"
#include "ClipWriter.h"

namespace hm
{
    namespace theme = gv::theme;
    using ui::font;

    namespace
    {
        void styleTitle (juce::Label& l)
        {
            l.setFont (font (11.5f, true));
            l.setColour (juce::Label::textColourId, theme::dimText);
        }

        juce::String lengthText (double beats, double perBar)
        {
            if (beats <= 0.01) return {};
            const double bars = beats / perBar;
            if (bars >= 0.95 && std::abs (bars - std::round (bars)) < 0.13)
                return juce::String ((int) std::round (bars)) + ((int) std::round (bars) == 1 ? " bar" : " bars");
            return juce::String (beats, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " beats";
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
    struct HarmonyEditor::SourceList final : public juce::Component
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
    };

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
                    ed.showTab (1);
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

        // ---------------------------------------------------------- History
        struct HistoryPage final : Page
        {
            explicit HistoryPage (HarmonyEditor& e) : Page (e)
            {
                addAndMakeVisible (grid);
                grid.columns = 5;
                grid.cardHeight = 66;
                addAndMakeVisible (hint);
                hint.setFont (font (12.0f));
                hint.setColour (juce::Label::textColourId, theme::dimText);
                addAndMakeVisible (rangeBox);
                rangeBox.addItemList ({ "Last 4 chords", "Last 8 chords", "Last 16 chords", "All" }, 1);
                rangeBox.setSelectedId (1);
                addAndMakeVisible (lengthBox);
                lengthBox.addItemList ({ "As played", "1 bar each", "2 bars each", "Half bar each" }, 1);
                lengthBox.setSelectedId (1);
                addAndMakeVisible (playButton);
                playButton.onClick = [this] { const auto [ev, len] = progression(); ed.auditionEvents (ev, len); };
                addAndMakeVisible (clearButton);
                clearButton.onClick = [this] { ed.proc.tracker().clear(); ed.refreshAll(); };
                dragProg = std::make_unique<gv::DragButton> ("DRAG PROGRESSION");
                dragProg->disabledHint = "play some chords first";
                dragProg->onDrag = [this] (juce::Component* src)
                {
                    const auto [ev, len] = progression();
                    if (! ev.empty()) ed.dragEvents (ev, len, "Progression " + names(), src);
                };
                addAndMakeVisible (*dragProg);
            }

            std::vector<TimedChord> chords() const
            {
                const auto& h = ed.proc.tracker().history();
                const int want = rangeBox.getSelectedId() == 1 ? 4 : rangeBox.getSelectedId() == 2 ? 8 : rangeBox.getSelectedId() == 3 ? 16 : 1000;
                const size_t start = h.size() > (size_t) want ? h.size() - (size_t) want : 0;
                const double bar = ed.proc.beatsPerBar();
                const auto& hi = ed.proc.host();
                std::vector<TimedChord> out;
                for (size_t i = start; i < h.size(); ++i)
                {
                    double len = bar;
                    switch (lengthBox.getSelectedId())
                    {
                        case 1:
                        {
                            const double played = ed.proc.tracker().lengthOf (i, juce::Time::currentTimeMillis(), hi.ppq.load(), hi.playing.load(), hi.bpm.load());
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
                return out;
            }

            juce::String names() const
            {
                juce::StringArray s;
                for (auto& t : chords()) s.add (ed.chordName (t.chord));
                return s.joinIntoString ("-");
            }

            std::pair<std::vector<NoteEvent>, double> progression() const
            {
                const auto ch = chords();
                if (ch.empty()) return {};
                const auto s = ed.proc.settings;
                double total = 0;
                for (auto& t : ch) total += t.lengthBeats;
                const double bar = ed.proc.beatsPerBar();
                total = std::ceil (total / bar - 1e-6) * bar;
                return { renderProgression (ed.proc.currentPattern(), ch, (Instrument) s.instrument, (Spread) s.spread, s.octave, bar), total };
            }

            void refresh() override
            {
                grid.clear();
                const auto& h = ed.proc.tracker().history();
                const auto& hi = ed.proc.host();
                const double bar = ed.proc.beatsPerBar();
                for (size_t i = 0; i < h.size(); ++i)
                {
                    const auto c = h[i].chord;
                    auto& card = grid.add();
                    card.title = ed.chordName (c);
                    card.titleSize = 17.0f;
                    card.subtitle = lengthText (ed.proc.tracker().lengthOf (i, juce::Time::currentTimeMillis(), hi.ppq.load(), hi.playing.load(), hi.bpm.load()), bar);
                    const auto feels = feelsOf (c);
                    if (! feels.empty()) { card.accent = juce::Colour (feelLibrary()[(size_t) feels.front()].colour); card.detail = feelLibrary()[(size_t) feels.front()].name; }
                    card.selected = ed.proc.isPinned() && ed.focus() == c;
                    if (i + 1 == h.size()) card.badge = "NOW";
                    card.setTooltip ("Click to hold this chord and explore it, drag for a MIDI clip");
                    card.onClick = [this, c] { ed.proc.pin (c); ed.select (c); };
                    card.onDrag = [this, c] (juce::Component* src) { ed.dragChord (c, src); };
                }
                grid.layout();
                hint.setText (h.empty() ? "Play some chords: every change shows up here, in order. Then drag the whole progression out with any rhythm."
                                        : juce::String (h.size()) + " chords so far. Click one to hold it and explore it.  Progression: " + names(),
                              juce::dontSendNotification);
                dragProg->setEnabledState (! h.empty());
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                hint.setBounds (r.removeFromTop (20));
                r.removeFromTop (4);
                auto bottom = r.removeFromBottom (54);
                rangeBox.setBounds (bottom.removeFromLeft (140).withSizeKeepingCentre (140, 26));
                bottom.removeFromLeft (8);
                lengthBox.setBounds (bottom.removeFromLeft (140).withSizeKeepingCentre (140, 26));
                bottom.removeFromLeft (8);
                playButton.setBounds (bottom.removeFromLeft (70).withSizeKeepingCentre (70, 26));
                bottom.removeFromLeft (8);
                clearButton.setBounds (bottom.removeFromLeft (70).withSizeKeepingCentre (70, 26));
                dragProg->setBounds (bottom.removeFromRight (220));
                r.removeFromBottom (6);
                grid.setBounds (r);
            }

            ui::CardGrid grid;
            juce::Label hint;
            juce::ComboBox rangeBox, lengthBox;
            juce::TextButton playButton { "Play" }, clearButton { "Clear" };
            std::unique_ptr<gv::DragButton> dragProg;
        };
    }

    // ==================================================================== Editor
    HarmonyEditor::HarmonyEditor (HarmonyProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&lnf);

        // Header
        addAndMakeVisible (chordLabel);
        chordLabel.setFont (font (40.0f, true));
        chordLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (chordSub);
        chordSub.setFont (font (13.0f));
        chordSub.setColour (juce::Label::textColourId, theme::dimText);
        addAndMakeVisible (modeLabel);
        modeLabel.setFont (font (11.0f, true));
        modeLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (linkLabel);
        linkLabel.setFont (font (12.0f));
        linkLabel.setJustificationType (juce::Justification::centredRight);
        linkLabel.setColour (juce::Label::textColourId, theme::dimText);
        addAndMakeVisible (holdButton);
        holdButton.setTooltip ("Freeze the current chord so you can explore it while you play other things");
        holdButton.onClick = [this]
        {
            if (proc.isPinned()) proc.unpin();
            else if (proc.lastLiveChord().valid) proc.pin (proc.lastLiveChord());
            refreshAll();
        };

        // Left panel
        styleTitle (playingTitle);
        addAndMakeVisible (playingTitle);
        addAndMakeVisible (keys);
        sourceList = std::make_unique<SourceList> (*this);
        addAndMakeVisible (*sourceList);
        styleTitle (altTitle);
        addAndMakeVisible (altTitle);
        addAndMakeVisible (altGrid);
        altGrid.columns = 2;
        altGrid.cardHeight = 38;
        addAndMakeVisible (keyLabel);
        keyLabel.setFont (font (12.0f));
        keyLabel.setColour (juce::Label::textColourId, theme::dimText);
        addAndMakeVisible (includeOwn);
        includeOwn.setToggleState (proc.settings.includeThisTrack, juce::dontSendNotification);
        includeOwn.onClick = [this] { proc.settings.includeThisTrack = includeOwn.getToggleState(); };

        // Tabs
        const char* tabNames[] = { "Feels", "Build a feel", "Scale / key", "Arpeggios", "History" };
        for (int i = 0; i < 5; ++i)
        {
            auto* b = tabButtons.add (new juce::TextButton (tabNames[i]));
            b->setRadioGroupId (77);
            b->setClickingTogglesState (true);
            b->onClick = [this, i] { showTab (i); };
            addAndMakeVisible (b);
        }
        pages.add (new FeelsPage (*this));
        pages.add (new BuildPage (*this));
        pages.add (new ScalesPage (*this));
        pages.add (new ArpPage (*this));
        pages.add (new HistoryPage (*this));
        for (auto* pg : pages) addChildComponent (pg);

        // Footer
        styleTitle (selTitle);
        selTitle.setText ("SELECTED", juce::dontSendNotification);
        addAndMakeVisible (selTitle);
        addAndMakeVisible (selName);
        selName.setFont (font (24.0f, true));
        addAndMakeVisible (selNotes);
        selNotes.setFont (font (12.0f));
        selNotes.setColour (juce::Label::textColourId, theme::dimText);
        addAndMakeVisible (fret);

        for (auto* l : { &instLabel, &spreadLabel, &octLabel, &barsLabel, &patLabel }) { styleTitle (*l); addAndMakeVisible (l); }
        for (int i = 0; i < numInstruments; ++i) instBox.addItem (instrumentName ((Instrument) i), i + 1);
        spreadBox.addItemList ({ "Close", "Open", "Wide" }, 1);
        for (int o = -2; o <= 2; ++o) octBox.addItem (o == 0 ? juce::String ("0") : (o > 0 ? "+" : "") + juce::String (o), o + 3);
        barsBox.addItem ("1 bar", 1); barsBox.addItem ("2 bars", 2); barsBox.addItem ("4 bars", 4); barsBox.addItem ("8 bars", 8);
        for (auto* b : { &instBox, &spreadBox, &octBox, &barsBox, &patBox }) addAndMakeVisible (b);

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

        addAndMakeVisible (playButton);
        playButton.onClick = [this] { if (selected.valid) auditionChord (selected); };
        addAndMakeVisible (stopButton);
        stopButton.onClick = [this] { proc.stopPreview(); };
        addAndMakeVisible (synthToggle);
        synthToggle.setToggleState (proc.settings.previewSynth, juce::dontSendNotification);
        synthToggle.setTooltip ("Hear previews through the built-in sound. Previews also go to MIDI out, so you can route them to any instrument.");
        synthToggle.onClick = [this] { proc.settings.previewSynth = synthToggle.getToggleState(); };

        dragButton = std::make_unique<gv::DragButton> ("DRAG MIDI");
        dragButton->disabledHint = "play or pick a chord";
        dragButton->onDrag = [this] (juce::Component* src) { if (selected.valid) dragChord (selected, src); };
        addAndMakeVisible (*dragButton);

        instBox.setSelectedId (proc.settings.instrument + 1, juce::dontSendNotification);
        spreadBox.setSelectedId (proc.settings.spread + 1, juce::dontSendNotification);
        octBox.setSelectedId (proc.settings.octave + 3, juce::dontSendNotification);
        barsBox.setSelectedId (proc.settings.bars, juce::dontSendNotification);
        rebuildPatternBox();

        selected = proc.focusChord();
        setResizable (true, true);
        setResizeLimits (980, 640, 2000, 1400);
        setSize (1180, 760);
        showTab (juce::jlimit (0, 4, proc.settings.tab));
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

    juce::String HarmonyEditor::chordName (const Chord& c) const
    {
        return c.valid ? juce::String (c.name (flats (c))) : juce::String ("-");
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

    void HarmonyEditor::refreshHeader()
    {
        const auto& d = proc.liveDetection();
        const auto c = proc.focusChord();
        if (proc.isPinned())
        {
            chordLabel.setText (chordName (c), juce::dontSendNotification);
            modeLabel.setText ("HELD", juce::dontSendNotification);
            modeLabel.setColour (juce::Label::backgroundColourId, theme::star.withAlpha (0.25f));
            holdButton.setButtonText ("Release");
        }
        else
        {
            juce::String nm = chordName (c);
            if (d.singleNote && d.chord.valid) nm = juce::String (pcName (d.chord.rootPc, flats (d.chord))) + " (note)";
            chordLabel.setText (d.heard == 0 && c.valid ? nm : nm, juce::dontSendNotification);
            modeLabel.setText (d.heard != 0 ? "LIVE" : "LAST HEARD", juce::dontSendNotification);
            modeLabel.setColour (juce::Label::backgroundColourId, (d.heard != 0 ? theme::playing : theme::dimText).withAlpha (0.25f));
            holdButton.setButtonText ("Hold");
        }
        chordLabel.setColour (juce::Label::textColourId, d.heard != 0 || proc.isPinned() ? theme::text : theme::dimText);

        juce::String sub;
        if (c.valid)
        {
            juce::StringArray tones;
            for (int pc : c.pcs()) tones.add (juce::String (pcName (pc, flats (c))) + " " + degreeLabel (pc - c.rootPc, c.el));
            sub << "Chord:  " << tones.joinIntoString ("   ");
            if (! proc.isPinned() && d.extras != 0)
            {
                juce::StringArray ex;
                for (int pc = 0; pc < 12; ++pc)
                    if (d.extras & (1u << pc)) ex.add (juce::String (pcName (pc, flats (c))) + " (" + degreeLabel (pc - c.rootPc, c.el) + ")");
                sub << "      Also playing:  " << ex.joinIntoString ("   ");
            }
            const auto feels = feelsOf (c);
            if (! feels.empty())
            {
                juce::StringArray fn;
                for (int f : feels) fn.add (feelLibrary()[(size_t) f].name);
                sub << "      Feel:  " << fn.joinIntoString (", ");
            }
        }
        else sub = "Play a chord on any linked track";
        chordSub.setText (sub, juce::dontSendNotification);

        const int linked = proc.getBus().readSources().size();
        linkLabel.setText (proc.getBus().isOpen() ? juce::String (linked) + (linked == 1 ? " track linked" : " tracks linked")
                                                  : juce::String ("Link unavailable"), juce::dontSendNotification);
    }

    void HarmonyEditor::refreshSources()
    {
        keys.lit.clear();
        for (const auto& s : proc.liveSources())
        {
            if (s.muted) continue;
            for (int n = 0; n < 128; ++n)
                if (s.notes[(size_t) n]) keys.lit.push_back ({ n, juce::Colour (s.colour) });
        }
        keys.repaint();
        sourceList->setSize (sourceList->getWidth(), sourceList->wantedHeight());
        sourceList->repaint();

        altGrid.clear();
        const auto& d = proc.liveDetection();
        for (const auto& a : d.alternatives)
        {
            auto& card = altGrid.add();
            card.title = chordName (a);
            card.titleSize = 14.0f;
            card.accent = theme::dimText;
            card.setTooltip ("Same notes, another name. Click to hold it and explore it this way.");
            card.onClick = [this, a] { proc.pin (a); select (a); };
            card.onDrag = [this, a] (juce::Component* src) { dragChord (a, src); };
        }
        altGrid.layout();

        const auto key = proc.songKey();
        keyLabel.setText (key.valid && key.confidence > 0.3
                            ? "Song key (guess): " + juce::String (pcName (key.keyPc, keyPrefersFlats (key.keyPc, key.minor))) + (key.minor ? " minor" : " major")
                            : juce::String ("Song key: listening..."), juce::dontSendNotification);
    }

    void HarmonyEditor::refreshFooter()
    {
        const auto& s = proc.settings;
        selName.setText (chordName (selected), juce::dontSendNotification);
        const auto v = voiceChord (selected, (Instrument) s.instrument, (Spread) s.spread, s.octave);
        selNotes.setText (selected.valid ? notesText (v.notes, selected) : juce::String(), juce::dontSendNotification);
        fret.voicing = v;
        fret.setVisible (v.isGuitar);
        fret.repaint();
        dragButton->setEnabledState (selected.valid);
        spreadBox.setEnabled (familyOf ((Instrument) s.instrument) == Family::Keys);
    }

    void HarmonyEditor::refreshAll()
    {
        refreshHeader();
        refreshSources();
        refreshFooter();
        pages[currentTab]->refresh();
    }

    void HarmonyEditor::timerCallback()
    {
        const auto focusNow = proc.focusChord();
        const auto fname = chordName (focusNow) + (proc.isPinned() ? "*" : "");

        if (fname != lastFocusName || proc.isPinned() != lastPinned)
        {
            // A new chord: everything is rebuilt around it, and the selection follows.
            lastPinned = proc.isPinned();
            selected = focusNow;
            selectionFollowsLive = true;
            refreshAll();
            lastFocusName = fname;
            lastVersion = proc.getUiVersion();
            return;
        }
        if (proc.getUiVersion() != lastVersion)
        {
            lastVersion = proc.getUiVersion();
            refreshHeader();
            refreshSources();
            if (currentTab == 4) pages[currentTab]->refresh();
        }
    }

    void HarmonyEditor::paint (juce::Graphics& g)
    {
        g.fillAll (theme::bg);
        auto r = getLocalBounds();
        auto header = r.removeFromTop (84);
        g.setColour (theme::panel);
        g.fillRect (header);
        g.setColour (theme::accent);
        g.fillRect (header.removeFromBottom (2));

        auto brand = getLocalBounds().removeFromTop (84).reduced (16, 14).removeFromLeft (190);
        g.setColour (theme::text);
        g.setFont (font (18.0f, true));
        g.drawText ("GROOVEVAULT", brand.removeFromTop (22), juce::Justification::centredLeft);
        g.setColour (theme::accent);
        g.drawText ("HARMONY", brand.removeFromTop (22), juce::Justification::centredLeft);
        g.setColour (theme::dimText);
        g.setFont (font (10.5f, true));
        g.drawText ("RED MEDIA", brand, juce::Justification::centredLeft);

        auto footer = getLocalBounds().removeFromBottom (108);
        g.setColour (theme::panel);
        g.fillRect (footer);
        g.setColour (theme::outline);
        g.drawHorizontalLine (footer.getY(), 0.0f, (float) getWidth());

        auto left = getLocalBounds().withTrimmedTop (84).withTrimmedBottom (108).removeFromLeft (320);
        g.setColour (theme::outline);
        g.drawVerticalLine (left.getRight(), (float) left.getY(), (float) left.getBottom());
    }

    void HarmonyEditor::resized()
    {
        auto r = getLocalBounds();

        // Header
        auto header = r.removeFromTop (84).reduced (16, 10);
        header.removeFromLeft (200);
        auto right = header.removeFromRight (200);
        holdButton.setBounds (right.removeFromTop (30).removeFromRight (100));
        linkLabel.setBounds (right.removeFromTop (24));
        auto line = header.removeFromTop (44);
        modeLabel.setBounds (line.removeFromLeft (90).withSizeKeepingCentre (84, 20));
        line.removeFromLeft (8);
        chordLabel.setBounds (line);
        chordSub.setBounds (header);

        // Footer
        auto footer = r.removeFromBottom (108).reduced (14, 8);
        auto sel = footer.removeFromLeft (250);
        selTitle.setBounds (sel.removeFromTop (16));
        selName.setBounds (sel.removeFromTop (32));
        selNotes.setBounds (sel);
        fret.setBounds (footer.removeFromLeft (96));
        footer.removeFromLeft (10);
        dragButton->setBounds (footer.removeFromRight (180).reduced (0, 6));
        footer.removeFromRight (10);
        auto playCol = footer.removeFromRight (120);
        playButton.setBounds (playCol.removeFromTop (30).reduced (2));
        stopButton.setBounds (playCol.removeFromTop (30).reduced (2));
        synthToggle.setBounds (playCol.removeFromTop (28));

        auto ctl = footer;
        auto labels = ctl.removeFromTop (18);
        auto boxes = ctl.removeFromTop (28);
        const int w = ctl.getWidth();
        auto place = [&] (juce::Label& l, juce::ComboBox& b, int width)
        {
            l.setBounds (labels.removeFromLeft (width));
            b.setBounds (boxes.removeFromLeft (width).reduced (2, 0));
        };
        place (instLabel, instBox, juce::jmax (130, w * 26 / 100));
        place (spreadLabel, spreadBox, juce::jmax (80, w * 14 / 100));
        place (octLabel, octBox, juce::jmax (60, w * 10 / 100));
        place (barsLabel, barsBox, juce::jmax (76, w * 14 / 100));
        place (patLabel, patBox, labels.getWidth());

        // Left panel
        auto left = r.removeFromLeft (320).reduced (12, 10);
        playingTitle.setBounds (left.removeFromTop (18));
        keys.setBounds (left.removeFromTop (56));
        left.removeFromTop (8);
        includeOwn.setBounds (left.removeFromBottom (24));
        keyLabel.setBounds (left.removeFromBottom (22));
        auto alt = left.removeFromBottom (110);
        altTitle.setBounds (alt.removeFromTop (18));
        altGrid.setBounds (alt);
        left.removeFromBottom (6);
        sourceList->setBounds (left.withHeight (juce::jmin (left.getHeight(), sourceList->wantedHeight())));

        // Tabs + page
        auto main = r.reduced (10, 8);
        auto tabs = main.removeFromTop (32);
        const int tw = tabs.getWidth() / juce::jmax (1, tabButtons.size());
        for (auto* b : tabButtons) b->setBounds (tabs.removeFromLeft (tw).reduced (2, 0));
        main.removeFromTop (6);
        for (auto* p : pages) p->setBounds (main);
    }
}
