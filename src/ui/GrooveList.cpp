#include "GrooveList.h"
#include "Theme.h"

namespace gv
{
    namespace
    {
        void drawStar (juce::Graphics& g, juce::Rectangle<float> r, bool filled)
        {
            juce::Path p;
            p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f, 0.0f);
            if (filled) { g.setColour (theme::star); g.fillPath (p); }
            else        { g.setColour (theme::dimText.withAlpha (0.6f)); g.strokePath (p, juce::PathStrokeType (1.2f)); }
        }

        void drawPlay (juce::Graphics& g, juce::Rectangle<float> r, bool active)
        {
            g.setColour (active ? theme::playing : theme::dimText);
            if (active)
            {
                // "now playing" bars
                const float w = r.getWidth() / 5.0f;
                g.fillRect (r.getX() + w * 0.5f, r.getY() + r.getHeight() * 0.35f, w, r.getHeight() * 0.65f);
                g.fillRect (r.getX() + w * 2.0f, r.getY(), w, r.getHeight());
                g.fillRect (r.getX() + w * 3.5f, r.getY() + r.getHeight() * 0.2f, w, r.getHeight() * 0.8f);
                return;
            }
            juce::Path p;
            p.addTriangle (r.getX() + r.getWidth() * 0.15f, r.getY(),
                           r.getX() + r.getWidth() * 0.15f, r.getBottom(),
                           r.getRight(), r.getCentreY());
            g.fillPath (p);
        }

        void drawHandle (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (theme::dimText.withAlpha (0.8f));
            for (int i = 0; i < 3; ++i)
                g.fillRect (r.getX(), r.getY() + r.getHeight() * (0.2f + 0.3f * (float) i), r.getWidth(), 1.6f);
        }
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

            if (selected)        g.fillAll (theme::accentDim);
            else if (row % 2)    g.fillAll (theme::panelHi.withAlpha (0.35f));

            const auto c = layoutRow (getWidth(), getHeight());
            drawStar (g, c.star.toFloat().withSizeKeepingCentre (14, 14), item->favourite);
            drawPlay (g, c.play.toFloat().withSizeKeepingCentre (11, 12), item->id == owner.playingId);

            g.setColour (theme::text);
            g.setFont (juce::FontOptions (14.5f));
            g.drawText (item->name, c.name, juce::Justification::centredLeft, true);

            g.setColour (theme::dimText);
            g.setFont (juce::FontOptions (13.5f));
            g.drawText (juce::String (juce::roundToInt (item->bpm)) + " BPM", c.bpm, juce::Justification::centredRight);
            g.drawText (item->style.substring (0, 1).toUpperCase() + item->style.substring (1), c.style,
                        juce::Justification::centredLeft, true);
            g.drawText (juce::String (juce::roundToInt (item->bars)) + (juce::roundToInt (item->bars) == 1 ? " bar" : " bars"),
                        c.bars, juce::Justification::centredLeft);
            g.drawText (item->kind, c.kind, juce::Justification::centredLeft, true);
            drawHandle (g, c.handle.toFloat().withSizeKeepingCentre (14, 12));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragStarted = false;
            const auto* item = itemOrNull();
            if (item == nullptr) return;

            const auto c = layoutRow (getWidth(), getHeight());
            region = c.star.contains (e.getPosition()) ? 1 : c.play.contains (e.getPosition()) ? 2 : 0;

            if (region == 1)      { if (owner.onToggleFavourite) owner.onToggleFavourite (*item); repaint(); }
            else if (region == 2) { owner.list.selectRow (row); if (owner.onPlay) owner.onPlay (*item); }
            else                    owner.list.selectRow (row);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (region != 0 || dragStarted || e.getDistanceFromDragStart() < 6)
                return;
            if (const auto* item = itemOrNull())
            {
                dragStarted = true;
                if (owner.onDragOut) owner.onDragOut (*item, this);
            }
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (region == 0)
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
        bool selected = false, dragStarted = false;
        int region = 0;
    };

    // ------------------------------------------------------------- GrooveList
    GrooveList::GrooveList()
    {
        list.setRowHeight (28);
        list.setColour (juce::ListBox::backgroundColourId, theme::panel);
        list.setMultipleSelectionEnabled (false);
        addAndMakeVisible (list);
    }

    GrooveList::Columns GrooveList::layoutRow (int width, int height)
    {
        Columns c;
        juce::Rectangle<int> r (0, 0, width, height);
        r.removeFromLeft (4);
        c.star   = r.removeFromLeft (26);
        c.play   = r.removeFromLeft (26);
        r.removeFromLeft (6);
        c.handle = r.removeFromRight (30);
        const bool narrow = width < 640;
        c.kind   = r.removeFromRight (narrow ? 0 : 60);
        c.bars   = r.removeFromRight (62);
        c.style  = r.removeFromRight (narrow ? 80 : 110);
        c.bpm    = r.removeFromRight (74).withTrimmedRight (14);
        c.name   = r;
        return c;
    }

    void GrooveList::setItems (std::vector<const LibraryItem*> newView)
    {
        const auto selectedRow = list.getSelectedRow();
        const juce::int64 selectedId = juce::isPositiveAndBelow (selectedRow, (int) view.size()) ? view[(size_t) selectedRow]->id : 0;

        view = std::move (newView);
        list.updateContent();
        setSelectedId (selectedId, false);
        repaint();   // header shows the count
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
        list.setBounds (getLocalBounds().withTrimmedTop (22));
    }

    void GrooveList::paint (juce::Graphics& g)
    {
        // Column header
        auto header = getLocalBounds().removeFromTop (22);
        g.setColour (theme::panelHi);
        g.fillRect (header);
        const auto c = layoutRow (getWidth() - list.getVerticalScrollBar().getWidth(), 22);
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Name (" + juce::String ((int) view.size()) + ")", c.name, juce::Justification::centredLeft);
        g.drawText ("Tempo", c.bpm, juce::Justification::centredRight);
        g.drawText ("Style", c.style, juce::Justification::centredLeft);
        g.drawText ("Length", c.bars, juce::Justification::centredLeft);
        g.drawText ("Type", c.kind, juce::Justification::centredLeft);
        g.drawText ("Drag", c.handle, juce::Justification::centredLeft);
    }
}
