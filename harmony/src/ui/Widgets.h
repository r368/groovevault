#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../theory/Patterns.h"
#include <algorithm>
#include <functional>
#include <optional>

namespace hm::ui
{
    // Red Media shared design ("Signal"): graphite greys, red only on the logo tile,
    // one signal colour per product. Harmony's is violet.
    namespace theme
    {
        const juce::Colour bg        { 0xff0d0e11 };   // bg0: window
        const juce::Colour panel     { 0xff15171b };   // bg1: cards
        const juce::Colour panelHi   { 0xff1c1f24 };   // bg2: controls
        const juce::Colour bg3       { 0xff252930 };
        const juce::Colour bg4       { 0xff2f343c };   // empty meter segments
        const juce::Colour outline   { 0xff2a2e35 };   // line
        const juce::Colour line2     { 0xff363b44 };
        const juce::Colour text      { 0xffecedf0 };
        const juce::Colour dimText   { 0xffa3a8b2 };   // text2
        const juce::Colour faintText { 0xff6b707b };   // text3
        const juce::Colour accent    { 0xff9d7fff };   // Harmony violet
        const juce::Colour accentDim { 0xff2c2547 };   // violet tint
        const juce::Colour brand     { 0xffe3262f };   // Red Media red (logo only)
        const juce::Colour playing   { 0xff3ddc84 };
        const juce::Colour star      { 0xffffc23d };
    }

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font monoFont (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain));
    }

    class LookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            using namespace theme;
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, accentDim);
            setColour (juce::TextButton::textColourOffId, dimText);
            setColour (juce::TextButton::textColourOnId, text);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, dimText);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDim);
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::headerTextColourId, faintText);
            setColour (juce::TextEditor::backgroundColourId, panelHi);
            setColour (juce::TextEditor::outlineColourId, outline);
            setColour (juce::TextEditor::focusedOutlineColourId, accent);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::ToggleButton::textColourId, dimText);
            setColour (juce::ToggleButton::tickColourId, accent);
            setColour (juce::ToggleButton::tickDisabledColourId, faintText);
            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::ListBox::outlineColourId, outline);
            setColour (juce::Label::textColourId, text);
            setColour (juce::ScrollBar::thumbColourId, line2);
            setColour (juce::TooltipWindow::backgroundColourId, bg3);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, line2);
            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, outline);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& requested, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            auto fill = on ? theme::accentDim : theme::panelHi;
            if (! on && requested != theme::panelHi) fill = requested;   // a button that asked for its own colour
            if (over && ! on) fill = theme::bg3;
            if (down) fill = fill.brighter (0.06f);
            g.setColour (fill);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (on ? theme::accent.withAlpha (0.8f) : theme::outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (13.0f, (float) h * 0.5f), true); }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (box.isEnabled() ? theme::panelHi : theme::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (box.hasKeyboardFocus (true) ? theme::accent : theme::outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
            juce::Path p;
            const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
            p.startNewSubPath (cx - 4, cy - 2); p.lineTo (cx, cy + 2); p.lineTo (cx + 4, cy - 2);
            g.setColour (theme::dimText);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
        juce::Font getPopupMenuFont() override { return font (13.5f); }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
        {
            // A small switch, as in the design.
            auto r = b.getLocalBounds().toFloat();
            auto sw = r.removeFromRight (30.0f).withSizeKeepingCentre (28.0f, 16.0f);
            const bool on = b.getToggleState();
            g.setColour (on ? theme::accent : theme::bg4);
            g.fillRoundedRectangle (sw, 8.0f);
            g.setColour (on ? juce::Colours::white : theme::dimText);
            g.fillEllipse (on ? sw.getRight() - 14.0f : sw.getX() + 2.0f, sw.getY() + 2.0f, 12.0f, 12.0f);
            g.setColour (over ? theme::text : theme::dimText);
            g.setFont (font (12.5f));
            g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedRight (6), juce::Justification::centredLeft, 1);
        }
    };

    // Five little bars: tension, confidence.
    inline void drawMeter (juce::Graphics& g, juce::Rectangle<float> r, double amount, juce::Colour on = theme::accent)
    {
        const int lit = juce::jlimit (0, 5, (int) std::round (amount * 5.0));
        const float gap = 2.0f, w = (r.getWidth() - 4 * gap) / 5.0f;
        for (int i = 0; i < 5; ++i)
        {
            g.setColour (i < lit ? on : theme::bg4);
            g.fillRoundedRectangle (r.getX() + (float) i * (w + gap), r.getCentreY() - 2.0f, w, 4.0f, 2.0f);
        }
    }

    // Drag glyph: six dots.
    inline void drawGrip (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        g.setColour (c);
        const float cx = r.getCentreX(), cy = r.getCentreY();
        for (int x = 0; x < 2; ++x)
            for (int y = 0; y < 3; ++y)
                g.fillEllipse (cx - 4.0f + (float) x * 6.0f, cy - 6.5f + (float) y * 5.0f, 2.6f, 2.6f);
    }

    // Small uppercase section label.
    inline void drawSectionLabel (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r)
    {
        g.setColour (theme::faintText);
        g.setFont (font (10.5f, true).withExtraKerningFactor (0.08f));
        g.drawText (t.toUpperCase(), r, juce::Justification::centredLeft);
    }

    // Primary button you press and drag onto a track.
    class DragButton final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit DragButton (juce::String t = "Drag MIDI", bool primary = true) : title (std::move (t)), isPrimary (primary) {}
        std::function<void (juce::Component*)> onDrag;
        std::function<void()> onClick;
        juce::String disabledHint { "play a chord first" }, subtitle { "drag onto a track" };

        void setEnabledState (bool e) { if (enabled != e) { enabled = e; repaint(); } }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            if (isPrimary)
            {
                g.setColour (enabled ? (hover ? theme::accent.brighter (0.12f) : theme::accent) : theme::panelHi);
                g.fillRoundedRectangle (r, 8.0f);
            }
            else
            {
                g.setColour (hover && enabled ? theme::bg3 : theme::panelHi);
                g.fillRoundedRectangle (r, 8.0f);
                g.setColour (enabled ? theme::accent.withAlpha (0.6f) : theme::outline);
                g.drawRoundedRectangle (r, 8.0f, 1.0f);
            }
            const auto ink = isPrimary && enabled ? juce::Colour (0xff15102b) : (enabled ? theme::text : theme::faintText);
            drawGrip (g, r.removeFromLeft (28.0f).withTrimmedLeft (8.0f), ink.withAlpha (0.8f));
            const bool two = r.getHeight() >= 40.0f;
            g.setColour (ink);
            g.setFont (font (14.0f, true));
            if (two)
            {
                auto top = r.removeFromTop (r.getHeight() * 0.55f);
                g.drawText (title, top, juce::Justification::centredBottom);
                g.setFont (font (11.0f));
                g.setColour (ink.withAlpha (0.75f));
                g.drawText (enabled ? subtitle : disabledHint, r.withTrimmedTop (2.0f), juce::Justification::centredTop);
            }
            else g.drawText (title, r.withTrimmedRight (10.0f), juce::Justification::centred);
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
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (enabled && ! started && e.mouseWasClicked() && onClick) onClick();
        }

    private:
        juce::String title;
        bool isPrimary = true, enabled = false, hover = false, started = false;
    };

    // A clickable, draggable tile: click to hear/select it, drag it onto a track for a MIDI clip.
    class Card final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        juce::String title, subtitle, detail, badge;
        juce::Colour accent = theme::accent;
        bool selected = false, highlighted = false, draggable = true;
        bool showBar = true;          // coloured strip on the left (feels)
        double tension = -1.0;        // 0..1 shows a 5-bar tension meter; < 0 hides it
        float titleSize = 20.0f;

        std::function<void()> onClick;
        std::function<void (juce::Component*)> onDrag;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (3.0f);
            g.setColour (selected ? theme::accentDim : (hover ? theme::panelHi : theme::panel));
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (selected ? theme::accent : (highlighted ? theme::accent.withAlpha (0.55f) : theme::outline));
            g.drawRoundedRectangle (r, 8.0f, selected ? 1.5f : 1.0f);
            if (showBar)
            {
                g.setColour (accent);
                g.fillRoundedRectangle (r.withWidth (3.0f).reduced (0.0f, 8.0f), 1.5f);
            }

            auto inner = r.reduced (12.0f, 8.0f);
            auto head = inner.removeFromTop (titleSize + 6.0f);
            if (badge.isNotEmpty())
            {
                g.setFont (monoFont (11.5f, true));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), badge) + 4.0f;
                g.setColour (theme::accent);
                g.drawText (badge, head.removeFromRight (w), juce::Justification::centredRight);
            }
            g.setColour (theme::text);
            g.setFont (font (titleSize, true));
            g.drawFittedText (title, head.toNearestInt(), juce::Justification::centredLeft, 1);

            juce::Rectangle<float> foot;
            if (tension >= 0.0 || (draggable && hover))
                foot = inner.removeFromBottom (12.0f);
            if (subtitle.isNotEmpty())
            {
                g.setColour (theme::dimText);
                g.setFont (font (12.0f));
                g.drawFittedText (subtitle, inner.removeFromTop (juce::jmin (inner.getHeight(), 32.0f)).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
            }
            if (detail.isNotEmpty() && inner.getHeight() >= 12.0f)
            {
                g.setColour (theme::faintText);
                g.setFont (monoFont (10.5f));
                g.drawFittedText (detail, inner.toNearestInt(), juce::Justification::topLeft, 1);
            }
            if (! foot.isEmpty())
            {
                if (tension >= 0.0) drawMeter (g, foot.withWidth (60.0f), tension);
                if (draggable) drawGrip (g, foot.removeFromRight (12.0f), hover ? theme::dimText : theme::faintText);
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
        std::vector<int> ghost;            // notes of the chord you're looking at (drawn as rings)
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
                g.setColour (colourOf (n).value_or (juce::Colour (0xffd7d9de)));
                g.fillRect (k);
                if (std::find (ghost.begin(), ghost.end(), n) != ghost.end())
                {
                    const float d = juce::jmin (ww - 4.0f, 9.0f);
                    g.setColour (theme::accent);
                    g.drawEllipse (k.getCentreX() - d / 2, k.getBottom() - d - (n % 12 == 0 ? 13.0f : 4.0f), d, d, 2.0f);
                }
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
                g.setColour (colourOf (n).value_or (juce::Colour (0xff1d2026)));
                g.fillRect (k);
                if (std::find (ghost.begin(), ghost.end(), n) != ghost.end())
                {
                    const float d = juce::jmin (k.getWidth() - 2.0f, 7.0f);
                    g.setColour (theme::accent);
                    g.drawEllipse (k.getCentreX() - d / 2, k.getBottom() - d - 3.0f, d, d, 2.0f);
                }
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

    // The chords so far, as a row of chips with roman numerals, plus a "next" slot.
    class ProgressionStrip final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        struct Chip { juce::String name, roman; bool current = false; };
        std::vector<Chip> chips;
        juce::String nextName, nextRoman;   // empty = "?"
        int maxChips = 8;
        std::function<void (int)> onClick;                           // index into chips; -1 = next slot
        std::function<void (int, juce::Component*)> onDrag;

        void paint (juce::Graphics& g) override
        {
            const auto slots = slotRects();
            for (int i = 0; i < (int) slots.size(); ++i)
            {
                auto r = slots[(size_t) i];
                const bool isNext = i == (int) slots.size() - 1;
                const bool hot = isNext ? hoverIndex == -1 : (i + firstShown()) == hoverIndex;
                if (isNext)
                {
                    juce::Path p; p.addRoundedRectangle (r.reduced (0.5f), 6.0f);
                    juce::Path dashed; const float dash[] = { 4.0f, 3.0f };
                    juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dash, 2);
                    g.setColour (nextName.isNotEmpty() ? theme::accent.withAlpha (0.8f) : theme::line2);
                    g.fillPath (dashed);
                    auto in = r.reduced (9.0f, 6.0f);
                    g.setColour (nextName.isNotEmpty() ? theme::accent : theme::faintText);
                    g.setFont (font (15.0f, true));
                    g.drawText (nextName.isNotEmpty() ? nextName : juce::String ("?"), in.removeFromTop (20.0f), juce::Justification::centredLeft);
                    g.setFont (monoFont (10.5f));
                    g.drawText (nextName.isNotEmpty() ? nextRoman : juce::String ("next"), in, juce::Justification::bottomLeft);
                    continue;
                }
                const auto& c = chips[(size_t) (i + firstShown())];
                g.setColour (c.current ? theme::accentDim : (hot ? theme::panelHi : theme::panel));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (c.current ? theme::accent : theme::outline);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                auto in = r.reduced (9.0f, 6.0f);
                g.setColour (theme::text);
                g.setFont (font (15.0f, true));
                g.drawFittedText (c.name, in.removeFromTop (20.0f).toNearestInt(), juce::Justification::centredLeft, 1);
                g.setColour (c.current ? theme::accent : theme::faintText);
                g.setFont (monoFont (10.5f));
                g.drawText (c.roman, in, juce::Justification::bottomLeft);
            }
            if (chips.empty())
            {
                g.setColour (theme::faintText);
                g.setFont (font (12.0f));
                auto r = getLocalBounds().toFloat().withTrimmedLeft (slots.back().getRight() + 12.0f);
                g.drawText ("Your chords appear here as you play, with their number in the key.", r, juce::Justification::centredLeft);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.getPosition()); if (h != hoverIndex) { hoverIndex = h; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hoverIndex = -2; repaint(); }
        void mouseDown (const juce::MouseEvent&) override { dragged = false; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragged || e.getDistanceFromDragStart() < 6) return;
            const int h = hit (e.getMouseDownPosition());
            if (h == -2) return;
            dragged = true;
            if (onDrag) onDrag (h, this);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (dragged || ! e.mouseWasClicked()) return;
            const int h = hit (e.getPosition());
            if (h != -2 && onClick) onClick (h);
        }

    private:
        int hoverIndex = -2;
        bool dragged = false;
        int firstShown() const { return juce::jmax (0, (int) chips.size() - (maxChips - 1)); }

        std::vector<juce::Rectangle<float>> slotRects() const
        {
            std::vector<juce::Rectangle<float>> out;
            const int shown = juce::jmin ((int) chips.size(), maxChips - 1);
            const float gap = 6.0f, w = ((float) getWidth() - gap * (float) (maxChips - 1)) / (float) maxChips;
            for (int i = 0; i <= shown; ++i)
                out.push_back ({ (float) i * (w + gap), 0.0f, w, (float) getHeight() });
            return out;
        }

        // chip index, -1 for next, -2 for nothing
        int hit (juce::Point<int> p) const
        {
            const auto slots = slotRects();
            for (int i = 0; i < (int) slots.size(); ++i)
                if (slots[(size_t) i].contains (p.toFloat()))
                    return i == (int) slots.size() - 1 ? -1 : i + firstShown();
            return -2;
        }
    };
}
