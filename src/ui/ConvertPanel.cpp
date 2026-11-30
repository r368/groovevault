#include "ConvertPanel.h"
#include "../export/MidiExporter.h"

namespace gv
{
    namespace
    {
        struct Cols { int noteW, hitsW, velW, laneW, playW; };
        constexpr Cols cols { 110, 60, 80, 200, 56 };
    }

    // ------------------------------------------------------------- NoteRow
    class ConvertPanel::NoteRow final : public juce::Component
    {
    public:
        explicit NoteRow (ConvertPanel& o) : owner (o)
        {
            laneBox.addItem ("(ignore this note)", 1);
            for (int i = 0; i < numLanes; ++i)
                laneBox.addItem (laneName ((Lane) i), i + 2);
            laneBox.onChange = [this]
            {
                if (note < 0) return;
                owner.processor.getConverter().setAssignment (note, laneBox.getSelectedId() - 2);
                owner.assignmentChanged();
            };
            addAndMakeVisible (laneBox);

            playButton.setButtonText ("Hear");
            playButton.setTooltip ("Play this drum on the built-in kit (and MIDI Out, in the output map)");
            playButton.onClick = [this]
            {
                const int lane = owner.processor.getConverter().getAssignment (note);
                if (lane >= 0)
                    owner.processor.auditionInternalNote (internalNoteForLane ((Lane) lane));
            };
            addAndMakeVisible (playButton);
        }

        void update (int row)
        {
            const auto& notes = owner.processor.getConverter().getNotes();
            if (! juce::isPositiveAndBelow (row, (int) notes.size())) { note = -1; return; }
            stat = notes[(size_t) row];
            note = stat.note;
            const int lane = owner.processor.getConverter().getAssignment (note);
            laneBox.setSelectedId (lane + 2, juce::dontSendNotification);
            playButton.setEnabled (lane >= 0);
            repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 3);
            r.removeFromLeft (cols.noteW + cols.hitsW + cols.velW);
            laneBox.setBounds (r.removeFromLeft (cols.laneW));
            r.removeFromLeft (6);
            playButton.setBounds (r.removeFromLeft (cols.playW));
        }

        void paint (juce::Graphics& g) override
        {
            if (note < 0) return;
            const int lane = owner.processor.getConverter().getAssignment (note);
            if (lane < 0) g.fillAll (theme::accentDim.withAlpha (0.35f));

            auto r = getLocalBounds().reduced (4, 0);
            g.setFont (juce::FontOptions (14.0f));
            g.setColour (theme::text);
            g.drawText (noteName (note), r.removeFromLeft (cols.noteW), juce::Justification::centredLeft);
            g.setColour (theme::dimText);
            g.drawText (juce::String (stat.hits), r.removeFromLeft (cols.hitsW), juce::Justification::centredLeft);
            g.drawText (juce::String (stat.minVel) + "-" + juce::String (stat.maxVel), r.removeFromLeft (cols.velW),
                        juce::Justification::centredLeft);
            r.removeFromLeft (cols.laneW + 6 + cols.playW + 10);

            juce::String out;
            if (lane < 0) out = "dropped";
            else
            {
                const int o = owner.processor.getOutputMap().outputNote ((Lane) lane);
                out = o >= 0 ? noteName (o) : "not in this map (dropped)";
            }
            g.setColour (lane < 0 ? theme::accent : theme::text);
            g.drawText (out, r, juce::Justification::centredLeft, true);
        }


    private:
        ConvertPanel& owner;
        juce::ComboBox laneBox;
        juce::TextButton playButton;
        ClipConverter::NoteStat stat;
        int note = -1;
    };

    // ---------------------------------------------------------- ConvertPanel
    ConvertPanel::ConvertPanel (GrooveVaultProcessor& p) : processor (p)
    {
        addAndMakeVisible (importButton);
        importButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Import a MIDI clip",
                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mid;*.midi");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadClip (fc.getResult()); });
        };

        addAndMakeVisible (pasteButton);
        pasteButton.setTooltip ("Paste a copied .mid file path (e.g. Shift+right-click > Copy as path in Explorer)");
        pasteButton.onClick = [this] { paste(); };

        addAndMakeVisible (clearButton);
        clearButton.onClick = [this] { processor.getConverter().clear(); refresh(); setStatus ({}); };

        addAndMakeVisible (sourceLabel);
        sourceLabel.setColour (juce::Label::textColourId, theme::dimText);
        addAndMakeVisible (sourceBox);
        sourceBox.setTooltip ("The drum VST/map this clip was written for. Notes are matched from it, then GM.");
        sourceBox.onChange = [this]
        {
            processor.converterSourceMap = sourceBox.getText();
            reassign();
        };

        table.setRowHeight (30);
        table.setColour (juce::ListBox::backgroundColourId, theme::panel);
        addAndMakeVisible (table);

        addAndMakeVisible (previewButton);
        previewButton.onClick = [this]
        {
            processor.previewConvertedClip();
            if (! processor.getHostState().isPlaying.load())
                processor.getPlayer().auditioning.store (true);
        };
        addAndMakeVisible (saveButton);
        saveButton.setTooltip ("Add the converted groove to your library (source: User)");
        saveButton.onClick = [this] { saveToLibrary(); };
        addAndMakeVisible (exportButton);
        exportButton.onClick = [this] { if (onExport) onExport(); };

        dragButton.disabledHint = "load a clip first";
        dragButton.onDrag = [this] (juce::Component* c) { if (onDragOut) onDragOut (c); };
        addAndMakeVisible (dragButton);

        rebuildSourceChoices();
        refresh();
    }

    void ConvertPanel::rebuildSourceChoices()
    {
        sourceBox.clear (juce::dontSendNotification);
        int id = 1;
        for (auto& m : processor.getDrumMaps().getMaps())
            sourceBox.addItem (m.name, id++);
        sourceBox.setText (processor.converterSourceMap, juce::dontSendNotification);
        if (sourceBox.getSelectedId() == 0) sourceBox.setSelectedId (1, juce::dontSendNotification);
    }

    void ConvertPanel::refresh()
    {
        rebuildSourceChoices();
        table.updateContent();
        table.repaint();

        const bool loaded = processor.getConverter().isLoaded();
        table.setVisible (loaded);
        for (auto* b : { &previewButton, &saveButton, &exportButton, &clearButton })
            b->setEnabled (loaded);
        dragButton.setEnabledState (loaded);
        repaint();
    }

    void ConvertPanel::setStatus (const juce::String& text, bool isError)
    {
        status = text;
        statusIsError = isError;
        repaint (infoArea);
    }

    void ConvertPanel::loadClip (const juce::File& f)
    {
        juce::String err;
        auto& conv = processor.getConverter();
        if (! conv.load (f, err))
        {
            setStatus (err, true);
            return;
        }
        reassign();
        setStatus ("Loaded " + f.getFileName() + ". Check each note's drum, then drag or export.");
    }

    void ConvertPanel::reassign()
    {
        auto& conv = processor.getConverter();
        if (conv.isLoaded())
            if (const auto* src = processor.getDrumMaps().find (processor.converterSourceMap))
                conv.autoAssign (*src);
        assignmentChanged();
    }

    void ConvertPanel::assignmentChanged()
    {
        refresh();
        if (processor.isPreviewingConverted())
            processor.previewConvertedClip();   // hear the change straight away
    }

    void ConvertPanel::paste()
    {
        auto text = juce::SystemClipboard::getTextFromClipboard().trim().unquoted().trim();
        juce::File f (juce::File::isAbsolutePath (text) ? text : juce::String());
        if (f.existsAsFile() && (f.hasFileExtension ("mid") || f.hasFileExtension ("midi")))
            loadClip (f);
        else
            setStatus ("The clipboard doesn't hold a path to a .mid file. Drag the clip onto GrooveVault, "
                       "or in Explorer use Shift+right-click > Copy as path.", true);
    }

    void ConvertPanel::saveToLibrary()
    {
        auto& conv = processor.getConverter();
        auto pattern = conv.buildPattern();
        if (pattern == nullptr) return;

        // Stored in GrooveVault's own notes so it behaves like every other library groove.
        const auto dir = LibraryManager::getRootDir().getChildFile ("User");
        auto file = dir.getChildFile (MidiExporter::safeFileName (conv.getName(), conv.getBpm()));
        file = file.getNonexistentSibling();
        if (! MidiExporter::writeToFile (*pattern, conv.getBpm(), conv.getName(), file))
        {
            setStatus ("Couldn't write to " + dir.getFullPathName(), true);
            return;
        }

        LibraryItem it;
        it.name = conv.getName();
        it.source = "User";
        it.licence = "Your own";
        it.path = file.getFullPathName();
        it.bpm = conv.getBpm();
        it.timeSigNum = conv.getTimeSigNum();
        it.timeSigDen = conv.getTimeSigDen();
        it.bars = conv.getBars();
        it.lengthBeats = conv.getLengthBeats();
        it.style = "user";
        it.kind = "beat";
        it.tags = "converted " + processor.converterSourceMap;

        const auto id = processor.getLibrary().addItem (it);
        if (id == 0) { setStatus ("Couldn't add it to the library database.", true); return; }
        setStatus ("Saved \"" + it.name + "\" to your library (Library tab, Source: User).");
        if (onSavedToLibrary) onSavedToLibrary (id);
    }

    int ConvertPanel::getNumRows()
    {
        return (int) processor.getConverter().getNotes().size();
    }

    juce::Component* ConvertPanel::refreshComponentForRow (int row, bool, juce::Component* existing)
    {
        auto* r = dynamic_cast<NoteRow*> (existing);
        if (r == nullptr) { delete existing; r = new NoteRow (*this); }
        r->update (row);
        return r;
    }

    void ConvertPanel::paint (juce::Graphics& g)
    {
        g.fillAll (theme::panel);

        auto& conv = processor.getConverter();
        auto info = infoArea.reduced (10, 2);
        g.setFont (juce::FontOptions (13.0f));
        if (conv.isLoaded())
        {
            g.setColour (theme::text);
            g.drawText (conv.getName() + "   |   " + juce::String (juce::roundToInt (conv.getBpm())) + " BPM   |   "
                            + juce::String (conv.getBars()) + " bars   |   " + juce::String ((int) conv.getNotes().size())
                            + " different notes" + (conv.numUnassigned() > 0 ? "   |   " + juce::String (conv.numUnassigned()) + " not assigned" : juce::String())
                            + "   |   output map: " + processor.getOutputMapName(),
                        info.removeFromTop (18), juce::Justification::centredLeft, true);
        }
        g.setColour (statusIsError ? theme::accent : theme::dimText);
        g.drawText (status, info, juce::Justification::centredLeft, true);

        // Column headers
        auto h = headerArea.reduced (4, 0);
        g.setColour (theme::panelHi);
        g.fillRect (headerArea);
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (12.0f));
        const auto& c = cols;
        g.drawText ("Note in clip", h.removeFromLeft (c.noteW), juce::Justification::centredLeft);
        g.drawText ("Hits", h.removeFromLeft (c.hitsW), juce::Justification::centredLeft);
        g.drawText ("Velocity", h.removeFromLeft (c.velW), juce::Justification::centredLeft);
        g.drawText ("Is this drum", h.removeFromLeft (c.laneW), juce::Justification::centredLeft);
        h.removeFromLeft (6 + c.playW + 10);
        g.drawText ("Exports as (" + processor.getOutputMapName() + ")", h, juce::Justification::centredLeft, true);

        if (! conv.isLoaded())
        {
            g.setColour (theme::dimText);
            g.setFont (juce::FontOptions (16.0f));
            g.drawText ("Drop a .mid clip here (from Ableton or Explorer), or use Import MIDI...",
                        table.getBounds(), juce::Justification::centred);
        }
    }

    void ConvertPanel::resized()
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (30);
        importButton.setBounds (top.removeFromLeft (120));
        top.removeFromLeft (6);
        pasteButton.setBounds (top.removeFromLeft (70));
        top.removeFromLeft (6);
        clearButton.setBounds (top.removeFromLeft (64));
        top.removeFromLeft (16);
        sourceLabel.setBounds (top.removeFromLeft (100));
        sourceBox.setBounds (top.removeFromLeft (juce::jmin (260, top.getWidth())));

        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (54);
        r.removeFromBottom (6);
        infoArea = r.removeFromBottom (40);

        headerArea = r.removeFromTop (22);
        table.setBounds (r);
        table.setVisible (processor.getConverter().isLoaded());

        dragButton.setBounds (bottom.removeFromRight (190));
        bottom.removeFromRight (10);
        auto b = bottom.withSizeKeepingCentre (bottom.getWidth(), 30);
        previewButton.setBounds (b.removeFromLeft (120));
        b.removeFromLeft (8);
        saveButton.setBounds (b.removeFromLeft (130));
        b.removeFromLeft (8);
        exportButton.setBounds (b.removeFromLeft (100));
    }
}
