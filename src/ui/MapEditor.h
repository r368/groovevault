#pragma once

#include "../engine/DrumMap.h"
#include "Theme.h"
#include <functional>

namespace gv
{
    // Overlay for making or editing a custom drum map: one row per drum,
    // the note your drum VST plays for it, plus optional extra notes it also uses.
    class MapEditor final : public juce::Component
    {
    public:
        MapEditor();

        void edit (const DrumMap& start, bool isNew);

        std::function<void (const DrumMap&)> onSave;   // caller saves and closes
        std::function<void()> onCancel;
        std::function<bool (const juce::String&)> nameIsTaken;   // built-ins can't be overwritten

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Row final : public juce::Component
        {
            Row();
            void resized() override;
            juce::Label lane;
            juce::ComboBox note;
            juce::TextEditor extra;
        };

        DrumMap collect() const;

        juce::TextEditor nameEditor;
        juce::Label nameLabel { {}, "Map name" }, hint;
        juce::Viewport viewport;
        juce::Component rowHolder;
        juce::OwnedArray<Row> rows;
        juce::TextButton saveButton { "Save map" }, cancelButton { "Cancel" };
        juce::String error;
    };
}
