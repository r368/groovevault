#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../library/LibraryItem.h"
#include <functional>
#include <vector>

namespace gv
{
    // The browser list: star, name, style, BPM, signature, bars, type, drag grip.
    // Click a column header to sort by it (click again to reverse).
    class GrooveList final : public juce::Component,
                             private juce::ListBoxModel
    {
    public:
        enum class Sort { None, Name, Style, Bpm, Bars, Type };

        GrooveList();

        void setItems (std::vector<const LibraryItem*> newView);
        const std::vector<const LibraryItem*>& getView() const noexcept { return view; }

        void setSelectedId (juce::int64 id, bool scrollTo);
        void setPlayingId (juce::int64 id);
        void refreshRows() { list.repaint(); }
        void setEmptyText (const juce::String& t) { emptyText = t; repaint(); }

        // Shown before the name in a row (e.g. the match % on Find by pattern).
        std::function<juce::String (const LibraryItem&)> badgeFor;

        Sort sort = Sort::None;
        bool sortDescending = false;
        std::function<void()> onSortChanged;
        static void applySort (std::vector<const LibraryItem*>& v, Sort s, bool descending);

        std::function<void (const LibraryItem&)> onSelect;
        std::function<void (const LibraryItem&)> onPlay;
        std::function<void (const LibraryItem&)> onToggleFavourite;
        std::function<void (const LibraryItem&, juce::Component*)> onDragOut;

        void resized() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

        struct Columns { juce::Rectangle<int> star, name, style, bpm, sig, bars, kind, handle; };
        static Columns layoutRow (int width, int height);
        static constexpr int headerH = 28, rowH = 34;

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
        juce::String emptyText;
    };
}
