#include "Theme.h"
#include "GVFonts.h"

namespace gv::theme
{
    // ---------------------------------------------------------------- fonts
    juce::Typeface::Ptr typeface (int which)
    {
        static juce::Typeface::Ptr faces[5];
        static const std::pair<const char*, int> data[5] = {
            { GVFonts::InterRegular_ttf,        GVFonts::InterRegular_ttfSize },
            { GVFonts::InterMedium_ttf,         GVFonts::InterMedium_ttfSize },
            { GVFonts::InterSemiBold_ttf,       GVFonts::InterSemiBold_ttfSize },
            { GVFonts::JetBrainsMonoRegular_ttf, GVFonts::JetBrainsMonoRegular_ttfSize },
            { GVFonts::JetBrainsMonoMedium_ttf,  GVFonts::JetBrainsMonoMedium_ttfSize } };
        which = juce::jlimit (0, 4, which);
        if (faces[which] == nullptr)
            faces[which] = juce::Typeface::createSystemTypefaceFor (data[which].first, (size_t) data[which].second);
        return faces[which];
    }

    juce::FontOptions ui (float size, int weight)
    {
        return juce::FontOptions (typeface (weight >= 600 ? 2 : weight >= 500 ? 1 : 0)).withHeight (size);
    }

    juce::FontOptions mono (float size, int weight)
    {
        return juce::FontOptions (typeface (weight >= 500 ? 4 : 3)).withHeight (size);
    }

    juce::Font label()
    {
        return juce::Font (ui (10.0f, 500)).withExtraKerningFactor (0.08f);
    }

    void drawSectionLabel (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> area)
    {
        g.setColour (text3);
        g.setFont (label());
        g.drawText (t.toUpperCase(), area, juce::Justification::centredLeft, true);
    }

    void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, rPanel);
        g.setColour (line);
        g.drawRoundedRectangle (r.reduced (0.5f), rPanel, 1.0f);
    }

    // ---------------------------------------------------------------- icons
    void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour c)
    {
        const float s = juce::jmin (area.getWidth(), area.getHeight()) / 20.0f;
        const auto o = area.getCentre() - juce::Point<float> (10.0f * s, 10.0f * s);
        auto P = [&] (float x, float y) { return juce::Point<float> (o.x + x * s, o.y + y * s); };
        juce::Path p;
        bool fill = false;

        switch (icon)
        {
            case Icon::Play:  p.addTriangle (P (6, 4), P (6, 16), P (16, 10)); fill = true; break;
            case Icon::Stop:  p.addRoundedRectangle (P (5, 5).x, P (5, 5).y, 10 * s, 10 * s, 1.5f * s); fill = true; break;
            case Icon::Capture: p.addEllipse (P (5, 5).x, P (5, 5).y, 10 * s, 10 * s); fill = true; break;
            case Icon::DragOut:
                p.startNewSubPath (P (10, 3)); p.lineTo (P (10, 13));
                p.startNewSubPath (P (6, 9));  p.lineTo (P (10, 13)); p.lineTo (P (14, 9));
                p.startNewSubPath (P (4, 17)); p.lineTo (P (16, 17));
                break;
            case Icon::Grip:
                for (int r = 0; r < 3; ++r)
                    for (int col = 0; col < 2; ++col)
                        p.addEllipse (P (7.2f + col * 4.0f, 4.7f + r * 4.5f).x, P (7.2f + col * 4.0f, 4.7f + r * 4.5f).y, 1.8f * s, 1.8f * s);
                fill = true;
                break;
            case Icon::Star:
            case Icon::StarFilled:
                p.addStar (P (10, 10.5f), 5, 3.6f * s, 8.0f * s, 0.0f);
                fill = icon == Icon::StarFilled;
                break;
            case Icon::Search:
                p.addEllipse (P (3.5f, 3.5f).x, P (3.5f, 3.5f).y, 10 * s, 10 * s);
                p.startNewSubPath (P (12, 12)); p.lineTo (P (16.5f, 16.5f));
                break;
            case Icon::Import:
            case Icon::Folder:
                p.startNewSubPath (P (3, 6)); p.lineTo (P (3, 15.5f)); p.lineTo (P (17, 15.5f)); p.lineTo (P (17, 7));
                p.lineTo (P (9.5f, 7)); p.lineTo (P (8, 4.5f)); p.lineTo (P (3, 4.5f)); p.closeSubPath();
                break;
            case Icon::Settings:
                p.startNewSubPath (P (3, 6));  p.lineTo (P (17, 6));
                p.startNewSubPath (P (3, 14)); p.lineTo (P (17, 14));
                p.addEllipse (P (10.5f, 4).x, P (10.5f, 4).y, 4 * s, 4 * s);
                p.addEllipse (P (5.5f, 12).x, P (5.5f, 12).y, 4 * s, 4 * s);
                break;
            case Icon::Info:
                p.addEllipse (P (3, 3).x, P (3, 3).y, 14 * s, 14 * s);
                p.startNewSubPath (P (10, 9)); p.lineTo (P (10, 14));
                p.startNewSubPath (P (10, 6.2f)); p.lineTo (P (10, 6.4f));
                break;
            case Icon::Drums:
                p.addEllipse (P (4, 4).x, P (4, 4).y, 12 * s, 5 * s);
                p.startNewSubPath (P (4, 6.5f)); p.lineTo (P (4, 13.5f));
                p.startNewSubPath (P (16, 6.5f)); p.lineTo (P (16, 13.5f));
                p.addCentredArc (P (10, 13.5f).x, P (10, 13.5f).y, 6 * s, 2.5f * s, 0.0f,
                                 juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi * 3.0f, true);
                break;
            case Icon::Melodic:
                p.startNewSubPath (P (8, 14)); p.lineTo (P (8, 4)); p.lineTo (P (16, 3)); p.lineTo (P (16, 12.5f));
                p.addEllipse (P (4, 12).x, P (4, 12).y, 4 * s, 4 * s);
                p.addEllipse (P (12, 11).x, P (12, 11).y, 4 * s, 4 * s);
                break;
            case Icon::Midi:
                p.addEllipse (P (3, 3).x, P (3, 3).y, 14 * s, 14 * s);
                for (auto pt : { P (6.5f, 10), P (8, 7), P (10, 6), P (12, 7), P (13.5f, 10) })
                    p.addEllipse (pt.x - 0.8f * s, pt.y - 0.8f * s, 1.6f * s, 1.6f * s);
                break;
            case Icon::Link:
                p.addRoundedRectangle (P (2.5f, 7).x, P (2.5f, 7).y, 8 * s, 6 * s, 3 * s);
                p.addRoundedRectangle (P (9.5f, 7).x, P (9.5f, 7).y, 8 * s, 6 * s, 3 * s);
                break;
            case Icon::Waveform:
                p.startNewSubPath (P (2, 10)); p.lineTo (P (5, 10)); p.lineTo (P (7, 5)); p.lineTo (P (10, 15));
                p.lineTo (P (12.5f, 7)); p.lineTo (P (14.5f, 12)); p.lineTo (P (16, 10)); p.lineTo (P (18, 10));
                break;
            case Icon::Close:
                p.startNewSubPath (P (5, 5)); p.lineTo (P (15, 15));
                p.startNewSubPath (P (15, 5)); p.lineTo (P (5, 15));
                break;
            case Icon::Plus:
                p.startNewSubPath (P (10, 4)); p.lineTo (P (10, 16));
                p.startNewSubPath (P (4, 10)); p.lineTo (P (16, 10));
                break;
            case Icon::Shuffle:
                p.startNewSubPath (P (3, 6)); p.lineTo (P (7, 6)); p.lineTo (P (13, 14)); p.lineTo (P (17, 14));
                p.startNewSubPath (P (3, 14)); p.lineTo (P (7, 14)); p.lineTo (P (13, 6)); p.lineTo (P (17, 6));
                p.startNewSubPath (P (15, 4)); p.lineTo (P (17, 6)); p.lineTo (P (15, 8));
                p.startNewSubPath (P (15, 12)); p.lineTo (P (17, 14)); p.lineTo (P (15, 16));
                break;
        }

        g.setColour (c);
        if (fill) g.fillPath (p);
        else      g.strokePath (p, juce::PathStrokeType (1.6f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawTile (juce::Graphics& g, juce::Rectangle<float> t)
    {
        g.setColour (brand);
        g.fillRoundedRectangle (t, t.getWidth() * 0.22f);
        g.setColour (juce::Colours::white);
        const float w = t.getWidth() / 9.0f;
        const float base = t.getBottom() - t.getHeight() * 0.24f;
        const float hs[] = { 0.30f, 0.52f, 0.40f };
        for (int i = 0; i < 3; ++i)
        {
            const float x = t.getX() + t.getWidth() * 0.27f + i * w * 1.7f;
            const float h = t.getHeight() * hs[i];
            g.fillRoundedRectangle (x, base - h, w, h, w * 0.3f);
        }
    }

    void drawLockup (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& family, const juce::String& variant)
    {
        auto a = area.toFloat();
        drawTile (g, a.removeFromLeft (28.0f).withSizeKeepingCentre (28.0f, 28.0f));
        a.removeFromLeft (10.0f);
        const auto top = a.removeFromTop (a.getHeight() * 0.42f);
        g.setColour (text3);
        g.setFont (label());
        g.drawText ("RED MEDIA", top, juce::Justification::bottomLeft);

        juce::AttributedString as;
        as.append (family + " ", juce::Font (ui (17.0f, 600)), text);
        as.append (variant, juce::Font (ui (17.0f, 600)), sig);
        as.setJustification (juce::Justification::topLeft);
        as.draw (g, a.withTrimmedTop (1.0f));
    }

    // ---------------------------------------------------------------- look and feel
    LookAndFeel::LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, bg0);
        setColour (juce::DocumentWindow::backgroundColourId, bg0);
        setColour (juce::TextButton::buttonColourId, bg2);
        setColour (juce::TextButton::buttonOnColourId, sig);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, bg2);
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, text3);
        setColour (juce::PopupMenu::backgroundColourId, bg2);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, bg3);
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, text3);
        setColour (juce::TextEditor::backgroundColourId, bg2);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::TextEditor::focusedOutlineColourId, sigSoft);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::highlightColourId, sigSoft);
        setColour (juce::CaretComponent::caretColourId, sig);
        setColour (juce::ToggleButton::textColourId, text2);
        setColour (juce::ToggleButton::tickColourId, sig);
        setColour (juce::ToggleButton::tickDisabledColourId, text3);
        setColour (juce::ListBox::backgroundColourId, bg1);
        setColour (juce::ListBox::outlineColourId, line);
        setColour (juce::Slider::thumbColourId, text);
        setColour (juce::Slider::trackColourId, sig);
        setColour (juce::Slider::backgroundColourId, bg4);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxHighlightColourId, sigSoft);
        setColour (juce::Slider::rotarySliderFillColourId, sig);
        setColour (juce::Slider::rotarySliderOutlineColourId, bg4);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, text);
        setColour (juce::ScrollBar::thumbColourId, bg4);
        setColour (juce::AlertWindow::backgroundColourId, bg1);
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, line);
        setColour (juce::TooltipWindow::backgroundColourId, bg3);
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, line2);
        setColour (juce::BubbleComponent::backgroundColourId, bg1);
        setColour (juce::BubbleComponent::outlineColourId, line2);
        setColour (juce::FileChooserDialogBox::titleTextColourId, text);
    }

    juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
    {
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
            return typeface (f.isBold() ? 2 : 0);
        return LookAndFeel_V4::getTypefaceForFont (f);
    }

    void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const bool primary = b.getProperties().getWithDefault ("primary", false);
        const bool ghost   = b.getProperties().getWithDefault ("ghost", false);

        juce::Colour fill = ghost ? juce::Colours::transparentBlack : bg2;
        if (primary)       fill = down ? sig.darker (0.2f) : over ? sig.brighter (0.08f) : sig;
        else if (on)       fill = sigTint;
        else if (down)     fill = bg4;
        else if (over)     fill = bg3;
        if (! b.isEnabled()) fill = ghost ? juce::Colours::transparentBlack : bg1;

        g.setColour (fill);
        g.fillRoundedRectangle (r, rCtl);
        if (! primary && ! ghost)
        {
            g.setColour (on ? sigSoft : line);
            g.drawRoundedRectangle (r, rCtl, 1.0f);
        }
    }

    juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int)
    {
        return juce::Font (ui (13.0f, 500));
    }

    void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
    {
        const bool primary = b.getProperties().getWithDefault ("primary", false);
        juce::Colour c = primary ? juce::Colours::white : b.getToggleState() ? sig : text;
        if (! b.isEnabled()) c = text3;
        g.setColour (c);
        g.setFont (getTextButtonFont (b, b.getHeight()));
        auto r = b.getLocalBounds().reduced (8, 0);

        if (b.getProperties().contains ("icon"))
        {
            const auto icon = (Icon) (int) b.getProperties()["icon"];
            const auto caption = b.getButtonText();
            const float tw = caption.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), caption);
            const float total = 16.0f + (caption.isEmpty() ? 0.0f : 8.0f + tw);
            auto rr = r.toFloat().withSizeKeepingCentre (juce::jmin ((float) r.getWidth(), total), (float) r.getHeight());
            drawIcon (g, icon, rr.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f), c);
            if (caption.isNotEmpty())
            {
                rr.removeFromLeft (8.0f);
                g.drawText (caption, rr, juce::Justification::centredLeft, false);
            }
            return;
        }
        g.drawText (b.getButtonText(), r, juce::Justification::centred, true);
    }

    // Toggle buttons are drawn as switches: label on the left, pill on the right.
    void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
    {
        auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        auto pill = r.removeFromRight (30.0f).withSizeKeepingCentre (30.0f, 16.0f);
        g.setColour (on ? sig : (over ? bg4.brighter (0.1f) : bg4));
        g.fillRoundedRectangle (pill, 8.0f);
        g.setColour (on ? juce::Colours::white : text2);
        const float d = 12.0f;
        g.fillEllipse (on ? pill.getRight() - d - 2.0f : pill.getX() + 2.0f, pill.getCentreY() - d / 2.0f, d, d);

        g.setColour (b.isEnabled() ? text2 : text3);
        g.setFont (ui (13.0f));
        g.drawText (b.getButtonText(), r.withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
    }

    void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.isMouseOver (true) ? bg3 : bg2);
        g.fillRoundedRectangle (r, rCtl);
        g.setColour (box.hasKeyboardFocus (true) ? sigSoft : line);
        g.drawRoundedRectangle (r, rCtl, 1.0f);

        // Small inline caption ("Drum map  General MIDI") when the box has one.
        const auto caption = box.getProperties()["caption"].toString();
        if (caption.isNotEmpty())
        {
            g.setColour (text3);
            g.setFont (ui (12.0f));
            g.drawText (caption, juce::Rectangle<float> (10.0f, 0.0f, (float) w, (float) h), juce::Justification::centredLeft);
        }

        juce::Path chev;
        const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
        chev.startNewSubPath (cx - 4.0f, cy - 2.0f);
        chev.lineTo (cx, cy + 2.0f);
        chev.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (text3);
        g.strokePath (chev, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&) { return juce::Font (ui (13.0f)); }

    void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
    {
        int left = 10;
        const auto caption = box.getProperties()["caption"].toString();
        if (caption.isNotEmpty())
            left += (int) std::ceil (juce::GlyphArrangement::getStringWidth (juce::Font (ui (12.0f)), caption)) + 6;
        l.setBounds (left, 1, box.getWidth() - left - 24, box.getHeight() - 2);
        l.setFont (getComboBoxFont (box));
        l.setBorderSize ({});
    }

    juce::Font LookAndFeel::getPopupMenuFont() { return juce::Font (ui (13.0f)); }

    void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
    {
        g.fillAll (bg2);
        g.setColour (line2);
        g.drawRect (0, 0, w, h);
    }

    void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e)
    {
        g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), rCtl);
    }

    void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
    {
        g.setColour (e.hasKeyboardFocus (true) ? sigSoft : line);
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), rCtl, 1.0f);
    }

    void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                        juce::Slider::SliderStyle, juce::Slider& s)
    {
        const float cy = (float) y + (float) h * 0.5f;
        auto track = juce::Rectangle<float> ((float) x, cy - 2.0f, (float) w, 4.0f);
        g.setColour (bg4);
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (s.isEnabled() ? sig : text3);
        g.fillRoundedRectangle (track.withRight (pos), 2.0f);
        g.setColour (text);
        g.fillEllipse (pos - 6.0f, cy - 6.0f, 12.0f, 12.0f);
    }

    // Ring knob: flat face, coloured arc from the left (or from the middle for +/- values).
    void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
    {
        const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float angle = start + pos * (end - start);
        const bool bipolar = s.getProperties().getWithDefault ("bipolar", false);
        const float from = bipolar ? (start + end) * 0.5f : start;

        juce::Path track, arc;
        track.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, start, end, true);
        g.setColour (bg4);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        arc.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (s.isEnabled() ? sig : text3);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (bg2);
        g.fillEllipse (c.x - radius + 6.0f, c.y - radius + 6.0f, (radius - 6.0f) * 2.0f, (radius - 6.0f) * 2.0f);
        g.setColour (text);
        const auto tip = c.getPointOnCircumference (radius - 8.0f, angle);
        const auto mid = c.getPointOnCircumference ((radius - 8.0f) * 0.35f, angle);
        g.drawLine ({ mid, tip }, 2.0f);
    }

    juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (juce::Font (mono (12.0f)));
        l->setColour (juce::Label::textColourId, text);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                     int thumbStart, int thumbSize, bool over, bool)
    {
        auto thumb = vertical ? juce::Rectangle<int> (x + 3, thumbStart, w - 6, thumbSize)
                              : juce::Rectangle<int> (thumbStart, y + 3, thumbSize, h - 6);
        g.setColour (over ? line2.brighter (0.2f) : bg4);
        g.fillRoundedRectangle (thumb.toFloat(), 2.0f);
    }

    juce::Font LookAndFeel::getLabelFont (juce::Label& l)
    {
        if (l.getProperties().contains ("mono")) return juce::Font (mono (12.0f));
        return l.getFont();
    }

    juce::Font LookAndFeel::getAlertWindowMessageFont() { return juce::Font (ui (13.0f)); }
    juce::Font LookAndFeel::getAlertWindowTitleFont()   { return juce::Font (ui (16.0f, 600)); }

    void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h);
        g.setColour (bg3);
        g.fillRoundedRectangle (r, rCtl);
        g.setColour (line2);
        g.drawRoundedRectangle (r.reduced (0.5f), rCtl, 1.0f);
        juce::AttributedString as;
        as.append (t, juce::Font (ui (12.5f)), text);
        as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (as, (float) w - 16.0f);
        tl.draw (g, r.reduced (8.0f, 6.0f));
    }

    juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent)
    {
        juce::AttributedString as;
        as.append (t, juce::Font (ui (12.5f)), text);
        as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (as, 300.0f);
        const int w = (int) std::ceil (tl.getWidth()) + 18, h = (int) std::ceil (tl.getHeight()) + 14;
        return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                     pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 18, w, h).constrainedWithin (parent);
    }

    void LookAndFeel::drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& path, juce::Image&)
    {
        g.setColour (bg1);
        g.fillPath (path);
        g.setColour (line2);
        g.strokePath (path, juce::PathStrokeType (1.0f));
    }
}
