#pragma once

#include "../../../src/ui/Theme.h"
#include "../theory/Patterns.h"
#include <functional>
#include <optional>

namespace hm::ui
{
    namespace theme = gv::theme;

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    // A clickable, draggable tile: click to hear/select it, drag it onto a track for a MIDI clip.
    class Card final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        juce::String title, subtitle, detail, badge;
        juce::Colour accent = theme::accent;
        bool selected = false, highlighted = false, draggable = true;
        float titleSize = 20.0f;

        std::function<void()> onClick;
        std::function<void (juce::Component*)> onDrag;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (selected ? theme::panelHi.brighter (0.08f) : (hover ? theme::panelHi : theme::panel));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (selected ? accent : (highlighted ? accent.withAlpha (0.7f) : theme::outline));
            g.drawRoundedRectangle (r, 7.0f, selected ? 2.0f : 1.0f);
            g.setColour (accent);
            g.fillRoundedRectangle (r.withWidth (4.0f), 2.0f);

            auto inner = r.reduced (12.0f, 6.0f).withTrimmedLeft (2.0f);
            if (badge.isNotEmpty())
            {
                g.setFont (font (10.5f, true));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), badge) + 12.0f;
                auto b = juce::Rectangle<float> (inner.getRight() - w, inner.getY() + 2.0f, w, 16.0f);
                g.setColour (accent.withAlpha (0.25f));
                g.fillRoundedRectangle (b, 4.0f);
                g.setColour (accent.brighter (0.3f));
                g.drawText (badge, b, juce::Justification::centred);
            }

            g.setColour (theme::text);
            g.setFont (font (titleSize, true));
            const float th = titleSize + 6.0f;
            g.drawFittedText (title, inner.removeFromTop (th).toNearestInt().withTrimmedRight (badge.isNotEmpty() ? 70 : 0),
                              juce::Justification::centredLeft, 1);
            if (subtitle.isNotEmpty())
            {
                g.setColour (theme::text.withAlpha (0.85f));
                g.setFont (font (12.5f));
                g.drawFittedText (subtitle, inner.removeFromTop (17.0f).toNearestInt(), juce::Justification::centredLeft, 1);
            }
            if (detail.isNotEmpty())
            {
                g.setColour (theme::dimText);
                g.setFont (font (11.5f));
                g.drawFittedText (detail, inner.toNearestInt(), juce::Justification::topLeft, 2);
            }
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
        void mouseDown (const juce::MouseEvent&) override  { dragged = false; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! draggable || dragged || e.getDistanceFromDragStart() < 6) return;
            dragged = true;
            if (onDrag) onDrag (this);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! dragged && e.mouseWasClicked() && onClick) onClick();
        }

    private:
        bool hover = false, dragged = false;
    };

    // Piano strip that shows every sounding note, coloured by the instrument playing it.
    class KeyStrip final : public juce::Component
    {
    public:
        struct Lit { int note; juce::Colour colour; };
        std::vector<Lit> lit;
        int lowNote = 24, highNote = 96;   // C0 .. C6 in Ableton naming

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r, 4.0f);
            r = r.reduced (2.0f);

            auto isBlack = [] (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; };
            int whites = 0;
            for (int n = lowNote; n <= highNote; ++n) if (! isBlack (n)) ++whites;
            const float ww = r.getWidth() / (float) whites;

            auto colourOf = [this] (int n) -> std::optional<juce::Colour>
            {
                for (auto& l : lit) if (l.note == n) return l.colour;
                return std::nullopt;
            };

            int wi = 0;
            std::vector<std::pair<int, float>> blacks;
            for (int n = lowNote; n <= highNote; ++n)
            {
                if (isBlack (n)) { blacks.push_back ({ n, r.getX() + wi * ww }); continue; }
                auto k = juce::Rectangle<float> (r.getX() + wi * ww, r.getY(), ww - 1.0f, r.getHeight());
                g.setColour (colourOf (n).value_or (juce::Colour (0xffd9dbe0)));
                g.fillRect (k);
                if (n % 12 == 0)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.45f));
                    g.setFont (font (8.5f));
                    g.drawText ("C" + juce::String (n / 12 - 2), k.removeFromBottom (11.0f), juce::Justification::centred);
                }
                ++wi;
            }
            for (auto [n, x] : blacks)
            {
                auto k = juce::Rectangle<float> (x - ww * 0.32f, r.getY(), ww * 0.64f, r.getHeight() * 0.6f);
                g.setColour (colourOf (n).value_or (juce::Colour (0xff1a1b1f)));
                g.fillRect (k);
            }
        }
    };

    // Guitar chord box for a voicing.
    class FretDiagram final : public juce::Component
    {
    public:
        Voicing voicing;

        void paint (juce::Graphics& g) override
        {
            if (! voicing.isGuitar) return;
            auto r = getLocalBounds().toFloat().reduced (6.0f, 4.0f);
            const int base = voicing.baseFret <= 1 ? 1 : voicing.baseFret;
            auto top = r.removeFromTop (12.0f);
            auto left = r.removeFromLeft (16.0f);
            const float sx = r.getWidth() / 5.0f, sy = r.getHeight() / 4.0f;

            g.setColour (theme::dimText);
            for (int s = 0; s < 6; ++s) g.drawVerticalLine ((int) (r.getX() + s * sx), r.getY(), r.getBottom());
            for (int f = 0; f <= 4; ++f) g.drawHorizontalLine ((int) (r.getY() + f * sy), r.getX(), r.getX() + 5 * sx);
            if (base == 1) g.fillRect (r.getX(), r.getY() - 2.0f, 5 * sx, 3.0f);
            else
            {
                g.setFont (font (10.0f));
                g.drawText (juce::String (base), left.withHeight (sy), juce::Justification::centred);
            }

            g.setFont (font (10.0f, true));
            for (int s = 0; s < 6; ++s)
            {
                const int f = voicing.frets[(size_t) s];
                const float x = r.getX() + s * sx;
                if (f < 0) { g.setColour (theme::dimText); g.drawText ("x", juce::Rectangle<float> (x - 6, top.getY(), 12, 12), juce::Justification::centred); }
                else if (f == 0) { g.setColour (theme::text); g.drawEllipse (x - 4, top.getY() + 2, 8, 8, 1.2f); }
                else
                {
                    const float y = r.getY() + ((float) (f - base) + 0.5f) * sy;
                    g.setColour (theme::accent);
                    g.fillEllipse (x - 5.5f, y - 5.5f, 11.0f, 11.0f);
                }
            }
        }
    };

    // Tiny piano roll of a clip.
    class MiniRoll final : public juce::Component
    {
    public:
        std::vector<NoteEvent> events;
        double lengthBeats = 4.0, beatsPerBar = 4.0;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r, 5.0f);
            r = r.reduced (6.0f);
            if (events.empty() || lengthBeats <= 0) return;
            int lo = 127, hi = 0;
            for (auto& e : events) { lo = juce::jmin (lo, e.note); hi = juce::jmax (hi, e.note); }
            lo -= 2; hi += 2;
            const float rowH = r.getHeight() / (float) (hi - lo + 1);
            for (double b = 0; b < lengthBeats; b += 1.0)
            {
                const float x = r.getX() + (float) (b / lengthBeats) * r.getWidth();
                g.setColour (std::fmod (b, beatsPerBar) < 0.001 ? theme::outline.brighter (0.3f) : theme::outline);
                g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            }
            for (auto& e : events)
            {
                const float x = r.getX() + (float) (e.beat / lengthBeats) * r.getWidth();
                const float w = juce::jmax (2.0f, (float) (e.length / lengthBeats) * r.getWidth() - 1.0f);
                const float y = r.getBottom() - (float) (e.note - lo + 1) * rowH;
                g.setColour (theme::accent.withAlpha (0.45f + 0.55f * (float) e.velocity / 127.0f));
                g.fillRoundedRectangle (x, y, w, juce::jmax (2.0f, rowH - 1.0f), 1.5f);
            }
        }
    };

    // Scrollable stack/grid of cards.
    class CardGrid final : public juce::Component
    {
    public:
        CardGrid() { viewport.setViewedComponent (&content, false); viewport.setScrollBarsShown (true, false); addAndMakeVisible (viewport); }

        int columns = 3, cardHeight = 86;

        Card& add()
        {
            auto* c = cards.add (new Card());
            content.addAndMakeVisible (c);
            return *c;
        }
        void clear() { cards.clear(); }
        int size() const { return cards.size(); }
        Card& operator[] (int i) { return *cards[i]; }

        void layout()
        {
            const int w = viewport.getWidth() - (viewport.isVerticalScrollBarShown() ? 10 : 0);
            const int cols = juce::jmax (1, columns);
            const int cw = w / cols;
            const int rows = (cards.size() + cols - 1) / cols;
            content.setSize (juce::jmax (1, w), juce::jmax (1, rows * cardHeight));
            for (int i = 0; i < cards.size(); ++i)
                cards[i]->setBounds ((i % cols) * cw, (i / cols) * cardHeight, cw, cardHeight);
        }

        void resized() override { viewport.setBounds (getLocalBounds()); layout(); }

    private:
        juce::Viewport viewport;
        juce::Component content;
        juce::OwnedArray<Card> cards;
    };
}
