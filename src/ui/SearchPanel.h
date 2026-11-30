#pragma once

#include "../PluginProcessor.h"
#include "Theme.h"

namespace gv
{
    // Step grid: rows are drums, columns are 16th notes. Click or drag to paint hits.
    class PatternGrid final : public juce::Component
    {
    public:
        GrooveQuery query;
        std::function<void()> onChange;
        std::function<void (int lane)> onAuditionLane;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

        static constexpr int labelWidth = 78;

    private:
        bool cellAt (juce::Point<int> p, int& lane, int& step) const;
        juce::Rectangle<float> cellBounds (int lane, int step) const;
        bool painting = false, paintValue = true, changed = false;
    };

    // "Find by pattern" page (top half): the grid, clip capture/loading, options.
    // The editor shows the matching grooves in its list underneath.
    class SearchPanel final : public juce::Component,
                              private juce::Timer
    {
    public:
        explicit SearchPanel (GrooveVaultProcessor& p);
        ~SearchPanel() override;

        std::function<void()> onQueryChanged;

        void loadClip (const juce::File& f);
        void setResultCount (int n);
        void refreshMaps();

        void paint (juce::Graphics&) override;
        void resized() override;

        static constexpr int preferredHeight = 262;

    private:
        void timerCallback() override;
        void queryChanged();
        void setQuery (const GrooveQuery& q, const juce::String& statusText);
        void startCapture();
        void finishCapture();
        int laneForClipNote (int note) const;

        GrooveVaultProcessor& processor;
        PatternGrid grid;
        juce::ComboBox barsBox, clipMapBox;
        juce::Label clipMapLabel { {}, "Clip's notes:" };
        juce::TextButton clearButton { "Clear" }, captureButton { "Capture from track" }, loadButton { "Load clip..." };
        juce::ToggleButton halfDoubleToggle { "Also match half-time / double-time" };
        std::unique_ptr<juce::FileChooser> chooser;

        juce::String status;
        int resultCount = -1;

        // capture
        bool capturing = false;
        double captureStart = -1.0;
        std::vector<GrooveVaultProcessor::CapturedNote> captured;

        juce::Rectangle<int> hintArea, statusArea;
    };
}
