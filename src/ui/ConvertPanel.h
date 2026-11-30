#pragma once

#include "../PluginProcessor.h"
#include "DragButton.h"

namespace gv
{
    // "Convert MIDI" page: load a clip, say which note is which drum, then preview,
    // save to the library, or export/drag it out in the output drum map.
    class ConvertPanel final : public juce::Component,
                               private juce::ListBoxModel
    {
    public:
        explicit ConvertPanel (GrooveVaultProcessor& p);

        void loadClip (const juce::File& f);
        void refresh();          // after the output map or the map list changed
        void setStatus (const juce::String& text, bool isError = false);

        std::function<void (juce::Component*)> onDragOut;   // drag the converted clip
        std::function<void()> onExport;
        std::function<void (juce::int64)> onSavedToLibrary;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        class NoteRow;

        int getNumRows() override;
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
        juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;

        void rebuildSourceChoices();
        void reassign();
        void assignmentChanged();
        void paste();
        void saveToLibrary();

        GrooveVaultProcessor& processor;

        juce::TextButton importButton { "Import MIDI..." }, pasteButton { "Paste" }, clearButton { "Clear" };
        juce::ComboBox sourceBox;
        juce::Label sourceLabel { {}, "Clip made for:" };
        juce::ListBox table { "notes", this };
        juce::TextButton previewButton { "Preview loop" }, saveButton { "Save to library" }, exportButton { "Export..." };
        DragButton dragButton { "Drag to a track" };
        juce::String status;
        bool statusIsError = false;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Rectangle<int> infoArea, headerArea;
    };
}
