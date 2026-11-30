#pragma once

#include "Theme.h"
#include <functional>

namespace gv
{
    // Big button you press and drag onto a DAW track.
    class DragButton final : public juce::Component
    {
    public:
        explicit DragButton (juce::String titleText = "DRAG MIDI") : title (std::move (titleText)) {}

        std::function<void (juce::Component*)> onDrag;
        bool enabled = false;
        juce::String disabledHint { "select a groove first" };

        void setEnabledState (bool e) { if (enabled != e) { enabled = e; repaint(); } }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            if (hover && enabled) { g.setColour (theme::sigTint); g.fillRoundedRectangle (r, theme::rPanel); }
            juce::Path p, dashed;
            p.addRoundedRectangle (r, theme::rPanel);
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
            g.setColour (enabled ? (hover ? theme::sig : theme::line2.brighter (0.2f)) : theme::line);
            g.fillPath (dashed);

            auto in = r.reduced (12.0f, 6.0f);
            theme::drawIcon (g, theme::Icon::DragOut, in.removeFromLeft (20.0f).withSizeKeepingCentre (20.0f, 20.0f), enabled ? theme::sig : theme::text3);
            in.removeFromLeft (10.0f);
            auto top = in.removeFromTop (in.getHeight() * 0.52f);
            g.setColour (enabled ? theme::text : theme::text3);
            g.setFont (theme::ui (13.0f, 500));
            g.drawText (title, top, juce::Justification::bottomLeft, true);
            g.setColour (theme::text3);
            g.setFont (theme::ui (11.5f));
            g.drawText (enabled ? juce::String ("MIDI, mapped for your drum map") : disabledHint, in.withTrimmedTop (1.0f), juce::Justification::topLeft, true);
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
        void mouseDown (const juce::MouseEvent&) override  { started = false; }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! enabled || started || e.getDistanceFromDragStart() < 4) return;
            started = true;
            if (onDrag) onDrag (this);
        }

    private:
        juce::String title;
        bool hover = false, started = false;
    };
}
