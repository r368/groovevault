#include "KitPanel.h"
#include "../PluginProcessor.h"

#if ! GV_MELODIC

namespace gv
{
    // ------------------------------------------------------------------ Pad
    class KitPanel::Pad final : public juce::Component,
                                public juce::FileDragAndDropTarget
    {
    public:
        Pad (KitPanel& o, int i) : owner (o), index (i) {}

        float flash = 0.0f;
        bool selected = false;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const auto& pad = owner.processor.getUserKit().getPad (index);
            const bool custom = pad.source.getNumSamples() > 0;

            g.setColour (dragOver ? theme::sigTint : hover ? theme::bg3 : theme::bg2);
            g.fillRoundedRectangle (r, theme::rPanel);
            if (flash > 0.01f)
            {
                g.setColour (theme::sig.withAlpha (0.28f * flash));
                g.fillRoundedRectangle (r, theme::rPanel);
            }
            g.setColour (selected || dragOver ? theme::sig : theme::line);
            g.drawRoundedRectangle (r, theme::rPanel, selected ? 1.5f : 1.0f);

            auto in = r.reduced (10.0f, 8.0f);
            g.setColour (theme::text);
            g.setFont (theme::ui (13.0f, 500));
            g.drawText (KitSampler::soundName (index), in.removeFromTop (18.0f), juce::Justification::centredLeft, true);
            g.setColour (custom ? theme::text2 : theme::text3);
            g.setFont (theme::ui (11.5f));
            g.drawText (custom ? pad.file.getFileNameWithoutExtension() : juce::String ("Built-in"),
                        in.removeFromTop (16.0f), juce::Justification::centredLeft, true);

            // Level / tune tags
            juce::String tags;
            if (std::abs (pad.gainDb) > 0.05f) tags << juce::String (pad.gainDb, 1) << " dB  ";
            if (std::abs (pad.tune) > 0.05f)   tags << (pad.tune > 0 ? "+" : "") << juce::String (pad.tune, 1) << " st";
            auto foot = in.removeFromBottom (14.0f);
            if (tags.isNotEmpty())
            {
                g.setColour (theme::text3);
                g.setFont (theme::mono (10.5f));
                g.drawText (tags.trim(), foot, juce::Justification::centredLeft, true);
            }

            // Mini waveform (or a flat line for the built-in sound)
            auto wave = in.reduced (0.0f, 4.0f);
            const int cols = juce::jmax (8, (int) wave.getWidth() / 2);
            const auto peaks = owner.processor.getUserKit().thumbnail (index, cols);
            if (peaks.empty())
            {
                g.setColour (theme::bg4);
                g.fillRect (wave.getX(), wave.getCentreY() - 0.5f, wave.getWidth(), 1.0f);
            }
            else
            {
                float mx = 0.0001f;
                for (auto p : peaks) mx = juce::jmax (mx, p);
                g.setColour (selected ? theme::sig : theme::sig.withAlpha (0.7f));
                const float cw = wave.getWidth() / (float) cols;
                for (int c = 0; c < cols; ++c)
                {
                    const float h = juce::jmax (1.0f, wave.getHeight() * peaks[(size_t) c] / mx);
                    g.fillRect (wave.getX() + cw * (float) c, wave.getCentreY() - h * 0.5f, juce::jmax (1.0f, cw - 0.6f), h);
                }
            }
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                owner.selectPad (index, false);
                juce::PopupMenu m;
                m.addItem (1, "Choose sample...");
                m.addItem (2, "Use the built-in sound", owner.processor.getUserKit().getPad (index).source.getNumSamples() > 0);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<Pad> (this)] (int r)
                {
                    if (safe == nullptr) return;
                    if (r == 1) safe->owner.chooseSampleFor (safe->index);
                    if (r == 2) { safe->owner.processor.getUserKit().clearPad (safe->index); safe->owner.refresh(); }
                });
                return;
            }
            owner.selectPad (index, true);
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            for (auto& f : files) if (UserKit::isAudioFile (f)) return true;
            return false;
        }
        void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override            { dragOver = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            dragOver = false;
            owner.dropFiles (files, index);
        }

    private:
        KitPanel& owner;
        const int index;
        bool hover = false, dragOver = false;
    };

    // ------------------------------------------------------------------ KitPanel
    KitPanel::KitPanel (GrooveVaultProcessor& p) : processor (p)
    {
        for (int i = 0; i < UserKit::numPads; ++i)
        {
            pads.push_back (std::make_unique<Pad> (*this, i));
            addAndMakeVisible (*pads.back());
        }

        for (auto* b : { &loadButton, &saveButton, &resetButton, &chooseButton, &clearButton })
            addAndMakeVisible (b);
        loadButton.getProperties().set ("icon", (int) theme::Icon::Folder);
        loadButton.onClick  = [this] { showLoadMenu(); };
        saveButton.onClick  = [this] { saveKit(); };
        resetButton.getProperties().set ("ghost", true);
        resetButton.setTooltip ("Put every pad back to the built-in sound");
        resetButton.onClick = [this]
        {
            processor.getUserKit().clearAll();
            setStatus ("Back to the built-in kit.");
            refresh();
        };
        chooseButton.getProperties().set ("icon", (int) theme::Icon::Waveform);
        chooseButton.onClick = [this] { chooseSampleFor (selected); };
        clearButton.getProperties().set ("ghost", true);
        clearButton.onClick = [this] { processor.getUserKit().clearPad (selected); refresh(); };

        auto setupKnob = [this] (juce::Slider& s, juce::Label& l, double lo, double hi, double step, const juce::String& suffix)
        {
            addAndMakeVisible (s);
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
            s.setRange (lo, hi, step);
            s.setTextValueSuffix (suffix);
            s.setDoubleClickReturnValue (true, 0.0);
            addAndMakeVisible (l);
            l.setJustificationType (juce::Justification::centred);
            l.setFont (theme::label());
            l.setColour (juce::Label::textColourId, theme::text3);
            l.setInterceptsMouseClicks (false, false);
        };
        setupKnob (volume, volumeLabel, -24.0, 6.0, 0.1, " dB");
        setupKnob (tune, tuneLabel, -12.0, 12.0, 0.1, " st");
        tune.getProperties().set ("bipolar", true);
        volume.onValueChange = [this] { processor.getUserKit().setPadGain (selected, (float) volume.getValue()); pads[(size_t) selected]->repaint(); };
        tune.onValueChange   = [this] { processor.getUserKit().setPadTune (selected, (float) tune.getValue()); pads[(size_t) selected]->repaint(); };
        volume.setTooltip ("Pad level. Double-click for 0 dB.");
        tune.setTooltip ("Pad pitch in semitones. Double-click to reset.");

        selectPad (0, false);
        startTimerHz (30);
    }

    KitPanel::~KitPanel() { stopTimer(); }

    void KitPanel::refresh()
    {
        auto& kit = processor.getUserKit();
        seenGeneration = kit.generation;
        const auto& pad = kit.getPad (selected);
        volume.setValue (pad.gainDb, juce::dontSendNotification);
        tune.setValue (pad.tune, juce::dontSendNotification);
        clearButton.setEnabled (pad.source.getNumSamples() > 0);
        for (auto& p : pads) p->repaint();
        repaint();
        if (onKitChanged) onKitChanged();
    }

    void KitPanel::selectPad (int pad, bool audition)
    {
        selected = juce::jlimit (0, UserKit::numPads - 1, pad);
        for (int i = 0; i < (int) pads.size(); ++i)
        {
            pads[(size_t) i]->selected = i == selected;
            pads[(size_t) i]->repaint();
        }
        if (audition)
            processor.auditionInternalNote (KitSampler::noteForSound (selected));
        refresh();
    }

    void KitPanel::chooseSampleFor (int pad)
    {
        selectPad (pad, false);
        chooser = std::make_unique<juce::FileChooser> ("Choose a sample for " + KitSampler::soundName (pad),
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       UserKit::audioWildcard());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, pad] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile())
                dropFiles ({ fc.getResult().getFullPathName() }, pad);
        });
    }

    bool KitPanel::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (auto& f : files)
            if (UserKit::isAudioFile (f) || juce::File (f).isDirectory()) return true;
        return false;
    }

    void KitPanel::filesDropped (const juce::StringArray& files, int, int)
    {
        dragOver = false;
        dropFiles (files, -1);
    }

    void KitPanel::dropFiles (const juce::StringArray& paths, int targetPad)
    {
        juce::Array<juce::File> audio;
        for (auto& s : paths)
        {
            const juce::File f (s);
            if (f.isDirectory())
            {
                for (const auto& e : juce::RangedDirectoryIterator (f, true, UserKit::audioWildcard(), juce::File::findFiles))
                {
                    audio.add (e.getFile());
                    if (audio.size() >= 400) break;
                }
            }
            else if (UserKit::isAudioFile (f))
                audio.add (f);
        }
        if (audio.isEmpty()) { setStatus ("No audio files there (WAV, AIFF, FLAC, OGG or MP3)."); return; }

        auto& kit = processor.getUserKit();
        if (audio.size() == 1)
        {
            const int pad = targetPad >= 0 ? targetPad : selected;
            juce::String err;
            if (kit.loadPad (pad, audio[0], err))
            {
                setStatus (audio[0].getFileName() + " is on " + KitSampler::soundName (pad) + ".");
                selectPad (pad, true);
            }
            else setStatus (err);
            return;
        }

        juce::StringArray skipped;
        const int placed = kit.autoAssign (audio, skipped);
        juce::String msg;
        msg << placed << " of " << audio.size() << " samples placed by name.";
        if (! skipped.isEmpty())
            msg << " Not placed: " << skipped.joinIntoString (", ", 0, 4) << (skipped.size() > 4 ? "..." : "")
                << ". Drop those on a pad yourself.";
        setStatus (msg);
        refresh();
    }

    void KitPanel::showLoadMenu()
    {
        juce::PopupMenu m;
        juce::Array<juce::File> kits;
        for (const auto& e : juce::RangedDirectoryIterator (UserKit::getFolder(), false, "*.gvkit", juce::File::findFiles))
            kits.add (e.getFile());
        kits.sort();
        for (int i = 0; i < kits.size(); ++i)
            m.addItem (100 + i, kits[i].getFileNameWithoutExtension());
        if (kits.isEmpty())
            m.addItem (1, "No saved kits yet", false);
        m.addSeparator();
        m.addItem (2, "Browse...");
        m.addItem (3, "Open kits folder");

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&loadButton), [this, kits] (int r)
        {
            auto load = [this] (const juce::File& f)
            {
                juce::StringArray missing;
                if (! processor.getUserKit().loadKitFile (f, missing)) { setStatus ("Couldn't read " + f.getFileName() + "."); return; }
                setStatus (missing.isEmpty() ? "Loaded " + processor.getUserKit().name + "."
                                             : "Loaded, but these samples are missing: " + missing.joinIntoString (", ", 0, 4));
                refresh();
            };
            if (r >= 100) load (kits[r - 100]);
            else if (r == 2)
            {
                chooser = std::make_unique<juce::FileChooser> ("Load a kit", UserKit::getFolder(), "*.gvkit");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [load] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) load (fc.getResult()); });
            }
            else if (r == 3)
            {
                UserKit::getFolder().createDirectory();
                UserKit::getFolder().startAsProcess();
            }
        });
    }

    void KitPanel::saveKit()
    {
        auto* w = new juce::AlertWindow ("Save kit", "Name this kit. It's saved with your library and listed under Load kit.",
                                         juce::MessageBoxIconType::NoIcon, this);
        const auto current = processor.getUserKit().name;
        w->addTextEditor ("name", current == "Built-in kit" ? juce::String ("My kit") : current);
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
        {
            if (r == 1)
            {
                const auto name = w->getTextEditorContents ("name");
                setStatus (processor.getUserKit().saveAs (name) ? "Saved " + processor.getUserKit().name + "."
                                                                : juce::String ("Couldn't save the kit."));
                refresh();
            }
        }), true);
    }

    void KitPanel::timerCallback()
    {
        auto& kit = processor.getUserKit();
        if (kit.generation != seenGeneration) refresh();

        for (int i = 0; i < (int) pads.size(); ++i)
        {
            auto& p = *pads[(size_t) i];
            const float peak = processor.getKit().takePadPeak (i);
            const float f = juce::jmax (p.flash * 0.82f, juce::jmin (1.0f, peak));
            if (std::abs (f - p.flash) > 0.01f || (f < 0.01f && p.flash > 0.0f))
            {
                p.flash = f < 0.01f ? 0.0f : f;
                p.repaint();
            }
        }
    }

    void KitPanel::paint (juce::Graphics& g)
    {
        auto t = topArea;
        g.setColour (theme::text);
        g.setFont (theme::ui (16.0f, 600));
        const auto& kit = processor.getUserKit();
        const int nameW = (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), kit.name)) + 12;
        g.drawText (kit.name, t.removeFromLeft (nameW), juce::Justification::centredLeft, true);
        g.setColour (theme::text3);
        g.setFont (theme::ui (12.5f));
        const int n = kit.numLoaded();
        g.drawText (n == 0 ? juce::String ("All built-in sounds") : juce::String (n) + " of 13 pads use your samples",
                    t.withTrimmedRight (300), juce::Justification::centredLeft, true);

        // Detail strip for the selected pad
        theme::drawPanel (g, detailArea.toFloat());
        auto d = detailArea.reduced (16, 12);
        const auto& pad = kit.getPad (selected);
        g.setColour (theme::text);
        g.setFont (theme::ui (15.0f, 600));
        g.drawText (KitSampler::soundName (selected), d.removeFromTop (22), juce::Justification::centredLeft, true);
        g.setColour (theme::text3);
        g.setFont (theme::mono (11.5f));
        const auto noteName = juce::MidiMessage::getMidiNoteName (KitSampler::noteForSound (selected), true, true, 3);
        g.drawText ("Note " + juce::String (KitSampler::noteForSound (selected)) + "  " + noteName,
                    d.removeFromTop (16), juce::Justification::centredLeft, true);
        d.removeFromTop (6);
        g.setColour (pad.source.getNumSamples() > 0 ? theme::text2 : theme::text3);
        g.setFont (theme::ui (12.0f));
        g.drawText (pad.source.getNumSamples() > 0 ? pad.file.getFullPathName() : juce::String ("Built-in sound. Drop a sample here or on the pad."),
                    d.removeFromTop (18).withTrimmedRight (420), juce::Justification::centredLeft, true);

        // Hint / status
        auto hint = getLocalBounds().removeFromBottom (24);
        g.setColour (status.isNotEmpty() ? theme::text2 : theme::text3);
        g.setFont (theme::ui (12.0f));
        g.drawText (status.isNotEmpty() ? status
                                        : juce::String ("Click a pad to hear it. Drop a sample on a pad, or drop a folder to fill the kit by file names (kick, snare, hat...)."),
                    hint, juce::Justification::centredLeft, true);

        if (dragOver)
        {
            g.setColour (theme::sig);
            g.drawRoundedRectangle (gridArea.toFloat().expanded (4.0f), theme::rPanel, 1.5f);
        }
    }

    void KitPanel::resized()
    {
        auto r = getLocalBounds();
        topArea = r.removeFromTop (36);
        {
            auto t = topArea.withSizeKeepingCentre (topArea.getWidth(), theme::ctlH);
            resetButton.setBounds (t.removeFromRight (64));
            t.removeFromRight (8);
            saveButton.setBounds (t.removeFromRight (90));
            t.removeFromRight (8);
            loadButton.setBounds (t.removeFromRight (104));
        }
        r.removeFromBottom (24);
        r.removeFromTop (8);
        detailArea = r.removeFromBottom (96);
        r.removeFromBottom (12);
        gridArea = r;

        const int cols = 7, rows = 2, gap = 8;
        const int pw = (gridArea.getWidth() - gap * (cols - 1)) / cols;
        const int ph = juce::jmin (130, (gridArea.getHeight() - gap * (rows - 1)) / rows);
        for (int i = 0; i < (int) pads.size(); ++i)
        {
            const int row = i / cols, col = i % cols;
            pads[(size_t) i]->setBounds (gridArea.getX() + col * (pw + gap), gridArea.getY() + row * (ph + gap), pw, ph);
        }

        auto d = detailArea.reduced (16, 10);
        auto knobs = d.removeFromRight (180);
        auto k1 = knobs.removeFromLeft (90), k2 = knobs;
        volumeLabel.setBounds (k1.removeFromTop (14));
        volume.setBounds (k1);
        tuneLabel.setBounds (k2.removeFromTop (14));
        tune.setBounds (k2);
        d.removeFromRight (16);
        auto btns = d.removeFromRight (230).withSizeKeepingCentre (230, theme::ctlH);
        chooseButton.setBounds (btns.removeFromLeft (128));
        btns.removeFromLeft (8);
        clearButton.setBounds (btns);
    }
}

#else

// Melodic has no kit page; these keep the linker happy and are never called.
namespace gv
{
    class KitPanel::Pad final : public juce::Component {};
    KitPanel::KitPanel (GrooveVaultProcessor& p) : processor (p) {}
    KitPanel::~KitPanel() = default;
    void KitPanel::paint (juce::Graphics&) {}
    void KitPanel::resized() {}
    bool KitPanel::isInterestedInFileDrag (const juce::StringArray&) { return false; }
    void KitPanel::filesDropped (const juce::StringArray&, int, int) {}
    void KitPanel::dropFiles (const juce::StringArray&, int) {}
    void KitPanel::refresh() {}
    void KitPanel::chooseSampleFor (int) {}
    void KitPanel::timerCallback() {}
    void KitPanel::selectPad (int, bool) {}
    void KitPanel::showLoadMenu() {}
    void KitPanel::saveKit() {}
}

#endif
