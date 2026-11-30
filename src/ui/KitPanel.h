#pragma once

#include "Theme.h"
#include <array>
#include <memory>

class GrooveVaultProcessor;

namespace gv
{
    // The Kit tab: the built-in kit's 13 pads. Drop your own samples on them, set level and
    // tune, and save the result as a kit. Drums plugin only.
    class KitPanel final : public juce::Component,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
    {
    public:
        explicit KitPanel (GrooveVaultProcessor&);
        ~KitPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override            { dragOver = false; repaint(); }

        // Loads files dropped anywhere in the plugin: one file goes to the selected pad, several
        // (or folders) are placed by name.
        void dropFiles (const juce::StringArray& files, int targetPad);
        void refresh();
        void chooseSampleFor (int pad);

        std::function<void()> onKitChanged;

    private:
        class Pad;
        void timerCallback() override;
        void selectPad (int pad, bool audition);
        void showLoadMenu();
        void saveKit();
        void setStatus (const juce::String& s) { status = s; repaint(); }

        GrooveVaultProcessor& processor;
        std::vector<std::unique_ptr<Pad>> pads;
        int selected = 0;

        juce::TextButton loadButton { "Load kit" }, saveButton { "Save kit" }, resetButton { "Reset" };
        juce::TextButton chooseButton { "Choose sample" }, clearButton { "Use built-in" };
        juce::Slider volume, tune;
        juce::Label volumeLabel { {}, "VOLUME" }, tuneLabel { {}, "TUNE" };
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String status;
        bool dragOver = false;
        int seenGeneration = -1;

        juce::Rectangle<int> topArea, gridArea, detailArea;
    };
}
