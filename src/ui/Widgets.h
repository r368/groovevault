#pragma once

#include "Theme.h"
#include "../engine/Pattern.h"
#include <functional>
#include <memory>

// Small Red Media controls shared by the editor and its panels.
namespace gv
{
    // ------------------------------------------------------------------ Segmented
    // A row of mutually exclusive options in one rounded box.
    class Segmented final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Segmented (juce::StringArray opts = {}) : options (std::move (opts)) {}

        void setOptions (juce::StringArray o) { options = std::move (o); selected = juce::jlimit (0, juce::jmax (0, options.size() - 1), selected); repaint(); }
        void setSelected (int i, bool notify = false)
        {
            i = juce::jlimit (0, juce::jmax (0, options.size() - 1), i);
            if (i == selected) return;
            selected = i;
            repaint();
            if (notify && onChange) onChange (selected);
        }
        int getSelected() const noexcept { return selected; }
        std::function<void (int)> onChange;
        float fontSize = 12.5f;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (theme::bg2);
            g.fillRoundedRectangle (r, theme::rCtl);
            g.setColour (theme::line);
            g.drawRoundedRectangle (r, theme::rCtl, 1.0f);
            if (options.isEmpty()) return;

            const float w = r.getWidth() / (float) options.size();
            for (int i = 0; i < options.size(); ++i)
            {
                auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
                if (i == selected)
                {
                    g.setColour (theme::bg4);
                    g.fillRoundedRectangle (cell.reduced (2.0f), theme::rCtl - 1.0f);
                }
                else if (i == hover)
                {
                    g.setColour (theme::bg3);
                    g.fillRoundedRectangle (cell.reduced (2.0f), theme::rCtl - 1.0f);
                }
                g.setColour (i == selected ? theme::text : theme::text2);
                g.setFont (theme::ui (fontSize, i == selected ? 500 : 400));
                g.drawText (options[i], cell.reduced (4.0f, 0.0f), juce::Justification::centred, true);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override  { setHover (indexAt (e.x)); }
        void mouseExit (const juce::MouseEvent&) override    { setHover (-1); }
        void mouseDown (const juce::MouseEvent& e) override  { if (isEnabled()) setSelected (indexAt (e.x), true); }

    private:
        int indexAt (int x) const { return options.isEmpty() ? -1 : juce::jlimit (0, options.size() - 1, x * options.size() / juce::jmax (1, getWidth())); }
        void setHover (int h) { if (h != hover) { hover = h; repaint(); } }

        juce::StringArray options;
        int selected = 0, hover = -1;
    };

    // ------------------------------------------------------------------ TabBar
    // Underlined text tabs with optional counts ("Library 6,858").
    class TabBar final : public juce::Component
    {
    public:
        struct Tab { juce::String name; int id = 0; int count = -1; bool visible = true; juce::String tip; };

        void addTab (const juce::String& name, int id, const juce::String& tip = {}) { tabs.push_back ({ name, id, -1, true, tip }); repaint(); }
        void setCount (int id, int count)        { for (auto& t : tabs) if (t.id == id && t.count != count) { t.count = count; repaint(); } }
        void setTabVisible (int id, bool v)      { for (auto& t : tabs) if (t.id == id) t.visible = v; repaint(); }
        void setCurrent (int id)                 { if (current != id) { current = id; repaint(); } }
        int getCurrent() const noexcept          { return current; }
        std::function<void (int)> onSelect;

        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::line);
            g.fillRect (0, getHeight() - 1, getWidth(), 1);
            for (auto& [r, t] : layout())
            {
                const bool on = t->id == current, over = t->id == hover;
                g.setFont (theme::ui (13.5f, on ? 500 : 400));
                g.setColour (on ? theme::text : over ? theme::text2.brighter (0.2f) : theme::text2);
                auto rr = r;
                g.drawText (t->name, rr.removeFromLeft (nameWidth (*t)), juce::Justification::centredLeft, false);
                if (t->count >= 0)
                {
                    g.setFont (theme::mono (11.5f));
                    g.setColour (on ? theme::text2 : theme::text3);
                    g.drawText (countText (t->count), rr.withTrimmedLeft (6), juce::Justification::centredLeft, false);
                }
                if (on)
                {
                    g.setColour (theme::sig);
                    g.fillRoundedRectangle (r.toFloat().withY ((float) getHeight() - 2.0f).withHeight (2.0f), 1.0f);
                }
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            int h = 0;
            for (auto& [r, t] : layout()) if (r.contains (e.getPosition())) h = t->id;
            if (h != hover) { hover = h; repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override { hover = 0; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            for (auto& [r, t] : layout())
                if (r.contains (e.getPosition()) && onSelect) { onSelect (t->id); return; }
        }

    private:
        static juce::String countText (int n)
        {
            if (n < 1000) return juce::String (n);
            return juce::String (n / 1000) + "," + juce::String (n % 1000).paddedLeft ('0', 3);
        }
        int nameWidth (const Tab& t) const
        {
            return (int) std::ceil (juce::GlyphArrangement::getStringWidth (juce::Font (theme::ui (13.5f, 500)), t.name));
        }
        std::vector<std::pair<juce::Rectangle<int>, const Tab*>> layout() const
        {
            std::vector<std::pair<juce::Rectangle<int>, const Tab*>> out;
            int x = 0;
            for (auto& t : tabs)
            {
                if (! t.visible) continue;
                int w = nameWidth (t);
                if (t.count >= 0)
                    w += 6 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (juce::Font (theme::mono (11.5f)), countText (t.count)));
                out.push_back ({ { x, 0, w, getHeight() }, &t });
                x += w + 22;
            }
            return out;
        }

        std::vector<Tab> tabs;
        int current = 0, hover = 0;
    };

    // ------------------------------------------------------------------ PlayButton
    class PlayButton final : public juce::Button
    {
    public:
        PlayButton() : juce::Button ("Play") {}
        bool playing = false;
        void setPlaying (bool p) { if (p != playing) { playing = p; repaint(); } }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            const float d = juce::jmin (r.getWidth(), r.getHeight());
            auto c = r.withSizeKeepingCentre (d, d);
            auto fill = isEnabled() ? theme::sig : theme::bg3;
            if (over && isEnabled()) fill = fill.brighter (0.08f);
            if (down) fill = fill.darker (0.15f);
            g.setColour (fill);
            g.fillEllipse (c);
            theme::drawIcon (g, playing ? theme::Icon::Stop : theme::Icon::Play, c.reduced (d * 0.28f),
                             isEnabled() ? juce::Colours::white : theme::text3);
        }
    };

    // ------------------------------------------------------------------ StepPreview
    // The loaded loop at a glance: hats / snare / kick lanes on a 16th grid (Drums) or a
    // mini piano roll (Melodic), with the playhead.
    class StepPreview final : public juce::Component
    {
    public:
        void setPattern (std::shared_ptr<const Pattern> p) { if (p != pattern) { pattern = std::move (p); repaint(); } }
        void setPlayhead (double pos, bool running)
        {
            if (std::abs (pos - playhead) > 0.002 || running != isRunning) { playhead = pos; isRunning = running; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds();
           #if GV_MELODIC
            paintRoll (g, r);
           #else
            paintDrums (g, r);
           #endif
        }

    private:
        static int laneFor (int note)
        {
            switch (note)
            {
                case 42: case 44: case 46: case 51: case 53: case 49: case 57: case 59: return 0;   // hats & cymbals
                case 38: case 37: case 39: case 40: return 1;                                      // snare, rim, clap
                case 35: case 36: return 2;                                                        // kick
                default: return -1;
            }
        }

        void paintDrums (juce::Graphics& g, juce::Rectangle<int> r)
        {
            const char* names[] = { "HAT", "SNARE", "KICK" };
            auto labels = r.removeFromLeft (44);
            const float laneH = (float) r.getHeight() / 3.0f;
            g.setFont (theme::label());
            for (int l = 0; l < 3; ++l)
            {
                g.setColour (theme::text3);
                g.drawText (names[l], labels.toFloat().withY ((float) r.getY() + laneH * (float) l).withHeight (laneH),
                            juce::Justification::centredLeft, false);
            }

            const double len = pattern != nullptr ? pattern->lengthBeats : 16.0;
            const int cells = juce::jlimit (4, 64, (int) std::round (len * 4.0));
            const double beatsPerCell = len / cells;
            const float cw = (float) r.getWidth() / (float) cells;

            std::array<std::vector<int>, 3> vel;
            for (auto& v : vel) v.assign ((size_t) cells, 0);
            if (pattern != nullptr)
                for (auto& e : pattern->events)
                    if (e.isNoteOn)
                        if (const int l = laneFor (e.note); l >= 0)
                        {
                            const int c = juce::jlimit (0, cells - 1, (int) std::floor (e.beat / beatsPerCell + 0.5) % cells);
                            vel[(size_t) l][(size_t) c] = juce::jmax (vel[(size_t) l][(size_t) c], e.velocity);
                        }

            const int stepsPerBeat = 4;
            const int cellsPerBar = juce::jmax (1, (int) std::round ((pattern != nullptr ? 4.0 * pattern->timeSigNum / juce::jmax (1, pattern->timeSigDen) : 4.0) * 4.0));
            for (int l = 0; l < 3; ++l)
                for (int c = 0; c < cells; ++c)
                {
                    auto cell = juce::Rectangle<float> ((float) r.getX() + cw * (float) c, (float) r.getY() + laneH * (float) l, cw, laneH)
                                    .reduced (juce::jmin (1.5f, cw * 0.12f), 2.0f);
                    const int v = vel[(size_t) l][(size_t) c];
                    if (v > 0)
                        g.setColour (theme::sig.withAlpha (0.35f + 0.65f * (float) v / 127.0f));
                    else
                        g.setColour (c % cellsPerBar == 0 ? theme::bg4 : (c / stepsPerBeat) % 2 == 0 ? theme::bg3 : theme::bg2.brighter (0.04f));
                    g.fillRoundedRectangle (cell, 2.0f);
                }

            drawPlayhead (g, r);
        }

        void paintRoll (juce::Graphics& g, juce::Rectangle<int> r)
        {
            g.setColour (theme::bg2);
            g.fillRoundedRectangle (r.toFloat(), theme::rCtl);
            if (pattern == nullptr || pattern->events.empty()) return;

            int lo = 127, hi = 0;
            for (auto& e : pattern->events) if (e.isNoteOn) { lo = juce::jmin (lo, e.note); hi = juce::jmax (hi, e.note); }
            if (lo > hi) return;
            lo -= 1; hi += 1;
            const float noteH = juce::jlimit (2.0f, 8.0f, (float) r.getHeight() / (float) (hi - lo + 1));
            const double len = pattern->lengthBeats;
            auto xFor = [&] (double beat) { return (float) r.getX() + (float) (beat / len) * (float) r.getWidth(); };
            auto yFor = [&] (int n) { return (float) r.getBottom() - (float) (n - lo + 1) * ((float) r.getHeight() / (float) (hi - lo + 1)); };

            // beats
            g.setColour (theme::line);
            for (int b = 1; b < (int) len; ++b)
                g.fillRect (xFor (b), (float) r.getY() + 2.0f, 1.0f, (float) r.getHeight() - 4.0f);

            std::array<double, 128> onAt; onAt.fill (-1.0);
            std::array<int, 128> velAt {};
            auto draw = [&] (int n, double from, double to, int v)
            {
                g.setColour (theme::sig.withAlpha (0.45f + 0.55f * (float) v / 127.0f));
                g.fillRoundedRectangle (juce::Rectangle<float> (xFor (from), yFor (n), juce::jmax (2.0f, xFor (to) - xFor (from) - 1.0f), noteH - 1.0f), 1.5f);
            };
            for (auto& e : pattern->events)
            {
                if (e.isNoteOn) { onAt[(size_t) e.note] = e.beat; velAt[(size_t) e.note] = e.velocity; }
                else if (onAt[(size_t) e.note] >= 0.0) { draw (e.note, onAt[(size_t) e.note], e.beat, velAt[(size_t) e.note]); onAt[(size_t) e.note] = -1.0; }
            }
            for (int n = 0; n < 128; ++n) if (onAt[(size_t) n] >= 0.0) draw (n, onAt[(size_t) n], len, velAt[(size_t) n]);
            drawPlayhead (g, r);
        }

        void drawPlayhead (juce::Graphics& g, juce::Rectangle<int> r)
        {
            if (! isRunning) return;
            const float x = (float) r.getX() + (float) playhead * (float) r.getWidth();
            g.setColour (theme::text.withAlpha (0.85f));
            g.fillRect (x - 0.75f, (float) r.getY(), 1.5f, (float) r.getHeight());
        }

        std::shared_ptr<const Pattern> pattern;
        double playhead = 0.0;
        bool isRunning = false;
    };

    // ------------------------------------------------------------------ DragTarget
    // Dashed "Drag to a track" box. Press and drag it onto a DAW track.
    class DragTarget final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        std::function<void (juce::Component*)> onDrag;
        bool enabled = false;
        juce::String title { "Drag to a track" }, subtitle { "MIDI" };

        void setEnabledState (bool e) { if (enabled != e) { enabled = e; repaint(); } }
        void setSubtitle (const juce::String& s) { if (s != subtitle) { subtitle = s; repaint(); } }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            if (hover && enabled) { g.setColour (theme::sigTint); g.fillRoundedRectangle (r, theme::rPanel); }
            juce::Path p;
            p.addRoundedRectangle (r, theme::rPanel);
            juce::Path dashed;
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
            g.setColour (enabled ? (hover ? theme::sig : theme::line2.brighter (0.2f)) : theme::line);
            g.fillPath (dashed);

            const auto c = enabled ? theme::text : theme::text3;
            auto inner = r.reduced (12.0f, 6.0f);
            theme::drawIcon (g, theme::Icon::DragOut, inner.removeFromLeft (20.0f).withSizeKeepingCentre (20.0f, 20.0f), enabled ? theme::sig : theme::text3);
            inner.removeFromLeft (10.0f);
            auto top = inner.removeFromTop (inner.getHeight() * 0.52f);
            g.setColour (c);
            g.setFont (theme::ui (13.0f, 500));
            g.drawText (title, top, juce::Justification::bottomLeft, true);
            g.setColour (theme::text3);
            g.setFont (theme::ui (11.5f));
            g.drawText (enabled ? subtitle : juce::String ("select a groove first"), inner.withTrimmedTop (1.0f), juce::Justification::topLeft, true);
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
        bool hover = false, started = false;
    };

    // ------------------------------------------------------------------ IconButton
    inline void makeIconButton (juce::TextButton& b, theme::Icon icon, const juce::String& tip, bool ghost = true)
    {
        b.getProperties().set ("icon", (int) icon);
        if (ghost) b.getProperties().set ("ghost", true);
        b.setTooltip (tip);
    }
}
