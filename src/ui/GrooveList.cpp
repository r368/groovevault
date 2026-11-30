#include "GrooveList.h"
#include "Theme.h"
#include <algorithm>

namespace gv
{
    namespace
    {
        void drawPlayingBars (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (theme::sig);
            const float w = r.getWidth() / 5.0f;
            const float hs[] = { 0.55f, 1.0f, 0.75f };
            for (int i = 0; i < 3; ++i)
                g.fillRect (r.getX() + w * (0.5f + 1.5f * (float) i), r.getBottom() - r.getHeight() * hs[i], w, r.getHeight() * hs[i]);
        }

        juce::String pretty (const juce::String& s) { return s.substring (0, 1).toUpperCase() + s.substring (1); }
    }

    // ------------------------------------------------------------------ Row
    class GrooveList::Row final : public juce::Component
    {
    public:
        explicit Row (GrooveList& o) : owner (o) {}

        void update (int newRow, bool isSelected) { row = newRow; selected = isSelected; repaint(); }

        void paint (juce::Graphics& g) override
        {
            const auto* item = itemOrNull();
            if (item == nullptr) return;

            const bool playing = item->id == owner.playingId;
            if (selected || playing)  g.fillAll (theme::sigTint);
            else if (isMouseOver())   g.fillAll (theme::bg2);
            g.setColour (theme::line.withAlpha (0.6f));
            g.fillRect (0, getHeight() - 1, getWidth(), 1);

            const auto c = layoutRow (getWidth(), getHeight());
            theme::drawIcon (g, item->favourite ? theme::Icon::StarFilled : theme::Icon::Star,
                             c.star.toFloat().withSizeKeepingCentre (16, 16), item->favourite ? theme::star : theme::text3);

            auto name = c.name;
            if (playing)
            {
                drawPlayingBars (g, name.removeFromLeft (14).toFloat().withSizeKeepingCentre (12, 11));
                name.removeFromLeft (8);
            }
            if (owner.badgeFor)
            {
                const auto badge = owner.badgeFor (*item);
                if (badge.isNotEmpty())
                {
                    g.setFont (theme::mono (12.0f, 500));
                    g.setColour (theme::sig);
                    const int bw = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), badge) + 10;
                    g.drawText (badge, name.removeFromLeft (bw), juce::Justification::centredLeft);
                }
            }
            g.setColour (theme::text);
            g.setFont (theme::ui (14.0f, 500));
            g.drawText (item->name, name, juce::Justification::centredLeft, true);

            g.setColour (theme::text2);
            g.setFont (theme::ui (13.0f));
            g.drawText (pretty (item->style), c.style, juce::Justification::centredLeft, true);
            g.setFont (theme::mono (12.5f));
            g.drawText (juce::String (juce::roundToInt (item->bpm)), c.bpm, juce::Justification::centredLeft);
            g.drawText (item->timeSigText(), c.sig, juce::Justification::centredLeft);
            g.drawText (juce::String (juce::roundToInt (item->bars)), c.bars, juce::Justification::centredLeft);

            if (c.kind.getWidth() > 0)
            {
                g.setFont (theme::ui (11.5f, 500));
                const auto k = pretty (item->kind);
                const float pw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), k) + 16.0f;
                auto pill = c.kind.toFloat().removeFromLeft (pw).withSizeKeepingCentre (pw, 20.0f);
                g.setColour (theme::bg3);
                g.fillRoundedRectangle (pill, 10.0f);
                g.setColour (theme::text2);
                g.drawText (k, pill, juce::Justification::centred);
            }

            if (isMouseOver (true) || selected)
                theme::drawIcon (g, theme::Icon::Grip, c.handle.toFloat().withSizeKeepingCentre (16, 16), theme::text3);
        }

        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragStarted = false;
            const auto* item = itemOrNull();
            if (item == nullptr) return;

            const auto c = layoutRow (getWidth(), getHeight());
            onStar = c.star.contains (e.getPosition());
            if (onStar) { if (owner.onToggleFavourite) owner.onToggleFavourite (*item); repaint(); }
            else          owner.list.selectRow (row);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (onStar || dragStarted || e.getDistanceFromDragStart() < 6)
                return;
            if (const auto* item = itemOrNull())
            {
                dragStarted = true;
                if (owner.onDragOut) owner.onDragOut (*item, this);
            }
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (! onStar)
                if (const auto* item = itemOrNull())
                    if (owner.onPlay) owner.onPlay (*item);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            owner.list.mouseWheelMove (e.getEventRelativeTo (&owner.list), w);
        }

    private:
        const LibraryItem* itemOrNull() const
        {
            return juce::isPositiveAndBelow (row, (int) owner.view.size()) ? owner.view[(size_t) row] : nullptr;
        }

        GrooveList& owner;
        int row = -1;
        bool selected = false, dragStarted = false, onStar = false;
    };

    // ------------------------------------------------------------- GrooveList
    GrooveList::GrooveList()
    {
        list.setRowHeight (rowH);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setMultipleSelectionEnabled (false);
        addAndMakeVisible (list);
    }

    GrooveList::Columns GrooveList::layoutRow (int width, int height)
    {
        Columns c;
        juce::Rectangle<int> r (0, 0, width, height);
        r.removeFromLeft (8);
        c.star   = r.removeFromLeft (28);
        r.removeFromLeft (6);
        c.handle = r.removeFromRight (36);
        const bool narrow = width < 620;
        c.kind   = r.removeFromRight (narrow ? 0 : 70);
        c.bars   = r.removeFromRight (48);
        c.sig    = r.removeFromRight (narrow ? 0 : 50);
        c.bpm    = r.removeFromRight (52);
        c.style  = r.removeFromRight (narrow ? 90 : 120);
        c.name   = r.withTrimmedRight (12);
        return c;
    }

    void GrooveList::applySort (std::vector<const LibraryItem*>& v, Sort s, bool desc)
    {
        if (s == Sort::None) return;
        std::stable_sort (v.begin(), v.end(), [s, desc] (const LibraryItem* a, const LibraryItem* b)
        {
            int c = 0;
            switch (s)
            {
                case Sort::Name:  c = a->name.compareNatural (b->name); break;
                case Sort::Style: c = a->style.compareNatural (b->style); break;
                case Sort::Bpm:   c = a->bpm < b->bpm ? -1 : (b->bpm < a->bpm ? 1 : 0); break;
                case Sort::Bars:  c = a->bars < b->bars ? -1 : (b->bars < a->bars ? 1 : 0); break;
                case Sort::Type:  c = a->kind.compare (b->kind); break;
                case Sort::None:  break;
            }
            return desc ? c > 0 : c < 0;
        });
    }

    void GrooveList::setItems (std::vector<const LibraryItem*> newView)
    {
        const auto selectedRow = list.getSelectedRow();
        const juce::int64 selectedId = juce::isPositiveAndBelow (selectedRow, (int) view.size()) ? view[(size_t) selectedRow]->id : 0;

        view = std::move (newView);
        list.updateContent();
        setSelectedId (selectedId, false);
        repaint();
    }

    void GrooveList::setSelectedId (juce::int64 id, bool scrollTo)
    {
        const juce::ScopedValueSetter<bool> svs (suppressSelectCallback, true);
        for (size_t i = 0; i < view.size(); ++i)
        {
            if (view[i]->id == id)
            {
                list.selectRow ((int) i, ! scrollTo, true);
                return;
            }
        }
        list.deselectAllRows();
    }

    void GrooveList::setPlayingId (juce::int64 id)
    {
        if (playingId != id) { playingId = id; list.repaint(); }
    }

    juce::Component* GrooveList::refreshComponentForRow (int row, bool selected, juce::Component* existing)
    {
        auto* r = dynamic_cast<Row*> (existing);
        if (r == nullptr)
        {
            delete existing;
            r = new Row (*this);
        }
        r->update (row, selected);
        return r;
    }

    void GrooveList::selectedRowsChanged (int lastRowSelected)
    {
        if (suppressSelectCallback) return;
        if (juce::isPositiveAndBelow (lastRowSelected, (int) view.size()) && onSelect)
            onSelect (*view[(size_t) lastRowSelected]);
    }

    void GrooveList::returnKeyPressed (int row)
    {
        if (juce::isPositiveAndBelow (row, (int) view.size()) && onPlay)
            onPlay (*view[(size_t) row]);
    }

    void GrooveList::resized()
    {
        list.setBounds (getLocalBounds().withTrimmedTop (headerH));
    }

    void GrooveList::paint (juce::Graphics& g)
    {
        auto header = getLocalBounds().removeFromTop (headerH);
        g.setColour (theme::line);
        g.fillRect (header.removeFromBottom (1));
        const auto c = layoutRow (getWidth() - list.getVerticalScrollBar().getWidth(), headerH);

        auto col = [&] (const char* text, juce::Rectangle<int> r, Sort s)
        {
            if (r.getWidth() <= 0) return;
            juce::String t (text);
            if (s != Sort::None && sort == s) t << (sortDescending ? "  v" : "  ^");
            g.setColour (s != Sort::None && sort == s ? theme::text2 : theme::text3);
            g.setFont (theme::label());
            g.drawText (t.toUpperCase(), r, juce::Justification::centredLeft, false);
        };
        col ("Name", c.name, Sort::Name);
        col ("Style", c.style, Sort::Style);
        col ("BPM", c.bpm, Sort::Bpm);
        col ("Sig", c.sig, Sort::None);
        col ("Bars", c.bars, Sort::Bars);
        col ("Type", c.kind, Sort::Type);
    }

    void GrooveList::paintOverChildren (juce::Graphics& g)
    {
        if (view.empty() && emptyText.isNotEmpty())
        {
            g.setColour (theme::text3);
            g.setFont (theme::ui (13.5f));
            g.drawFittedText (emptyText, getLocalBounds().withTrimmedTop (headerH).reduced (40, 20), juce::Justification::centred, 3);
        }
    }

    void GrooveList::mouseUp (const juce::MouseEvent& e)
    {
        if (e.y >= headerH) return;
        const auto c = layoutRow (getWidth() - list.getVerticalScrollBar().getWidth(), headerH);
        Sort s = Sort::None;
        if (c.name.contains (e.getPosition()))       s = Sort::Name;
        else if (c.style.contains (e.getPosition())) s = Sort::Style;
        else if (c.bpm.contains (e.getPosition()))   s = Sort::Bpm;
        else if (c.bars.contains (e.getPosition()))  s = Sort::Bars;
        else if (c.kind.contains (e.getPosition()))  s = Sort::Type;
        if (s == Sort::None) return;

        if (sort == s) { if (sortDescending) { sort = Sort::None; sortDescending = false; } else sortDescending = true; }
        else           { sort = s; sortDescending = false; }
        repaint();
        if (onSortChanged) onSortChanged();
    }
}
