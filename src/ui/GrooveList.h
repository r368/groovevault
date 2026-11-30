#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../library/LibraryItem.h"
#include <functional>
#include <vector>

namespace gv
{
    // The browser list. Each row: star, play, name, BPM, style, bars, kind, drag handle.
    class GrooveList final : public juce::Component,
                             private juce::ListBoxModel
    {
    public:
        GrooveList();

        void setItems (std::vector<const LibraryItem*> newView);
        const std::vector<const LibraryItem*>& getView() const noexcept { return view; }

        void setSelectedId (juce::int64 id, bool scrollTo);
        void setPlayingId (juce::int64 id);   // shows the play icon as active
        void refreshRows() { list.repaint(); }

        std::function<void (const LibraryItem&)> onSelect;         // click / arrow keys
        std::function<void (const LibraryItem&)> onPlay;           // play icon / double-click
        std::function<void (const LibraryItem&)> onToggleFavourite;
        std::function<void (const LibraryItem&, juce::Component*)> onDragOut;  // drag a row to the DAW

        void resized() override;
        void paint (juce::Graphics&) override;

        struct Columns { juce::Rectangle<int> star, play, name, bpm, style, bars, kind, handle; };
        static Columns layoutRow (int width, int height);

    private:
        class Row;

        int getNumRows() override { return (int) view.size(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
        juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;
        void selectedRowsChanged (int lastRowSelected) override;
        void returnKeyPressed (int row) override;

        juce::ListBox list { "grooves", this };
        std::vector<const LibraryItem*> view;
        juce::int64 playingId = 0;
        bool suppressSelectCallback = false;
    };
}
