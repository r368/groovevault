#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#ifndef GV_MELODIC
 #define GV_MELODIC 0
#endif

// Red Media plugin UI ("Signal" colours, "Clean" type, "Ring" knobs).
// Graphite greys, one signal colour per product (Drums red, Melodic amber), Inter for text,
// JetBrains Mono for values, 4 px grid, 28 px controls, radius 4 on controls and 6 on panels.
namespace gv::theme
{
    // Surfaces, darkest to lightest
    const juce::Colour bg0   { 0xff0d0e11 };   // window
    const juce::Colour bg1   { 0xff15171b };   // panels, header, sidebar
    const juce::Colour bg2   { 0xff1c1f24 };   // controls
    const juce::Colour bg3   { 0xff252930 };   // raised / hover
    const juce::Colour bg4   { 0xff2f343c };   // knob and slider tracks
    const juce::Colour line  { 0xff2a2e35 };
    const juce::Colour line2 { 0xff363b44 };
    const juce::Colour text  { 0xffecedf0 };
    const juce::Colour text2 { 0xffa3a8b2 };
    const juce::Colour text3 { 0xff6b707b };

    const juce::Colour brand { 0xffe3262f };   // Red Media tile only
    const juce::Colour sig   { GV_MELODIC ? 0xfff0a63c : 0xffe8333b };
    const juce::Colour sigTint = sig.withAlpha (0.16f);
    const juce::Colour sigSoft = sig.withAlpha (0.40f);
    const juce::Colour ok    { 0xff3ddc84 };   // playing
    const juce::Colour rec   { 0xffff3b44 };
    const juce::Colour star  { 0xffffc23d };

    // Older names used around the code base
    const juce::Colour bg       = bg0;
    const juce::Colour panel    = bg1;
    const juce::Colour panelHi  = bg3;
    const juce::Colour outline  = line;
    const juce::Colour dimText  = text3;
    const juce::Colour accent   = sig;
    const juce::Colour accentDim = sigTint;
    const juce::Colour playing  = ok;

    constexpr float rCtl = 4.0f, rPanel = 6.0f;
    constexpr int ctlH = 28;

    // ---------------------------------------------------------------- fonts
    juce::Typeface::Ptr typeface (int which);   // 0 Inter, 1 Inter Medium, 2 Inter SemiBold, 3 Mono, 4 Mono Medium
    juce::FontOptions ui (float size, int weight = 400);       // weight 400 / 500 / 600
    juce::FontOptions mono (float size, int weight = 400);
    juce::Font label();                                         // 10 px caps section label (draw uppercase)

    // ---------------------------------------------------------------- icons
    // 20 px grid, 1.6 px rounded strokes, scaled to `area`.
    enum class Icon { Play, Stop, Capture, DragOut, Grip, Star, StarFilled, Search, Import, Settings, Info,
                      Drums, Melodic, Midi, Link, Folder, Waveform, Close, Plus, Shuffle };
    void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour);

    // Red Media lockup: red tile with three level bars, "RED MEDIA" over "GrooveVault <variant>".
    void drawLockup (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& family, const juce::String& variant);
    void drawTile (juce::Graphics& g, juce::Rectangle<float> tile);

    void drawSectionLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area);
    void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill = bg1);

    // ---------------------------------------------------------------- look and feel
    class LookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();

        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        juce::Font getTextButtonFont (juce::TextButton&, int) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;

        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;

        void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
        void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;

        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
        juce::Label* createSliderTextBox (juce::Slider&) override;

        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                            int thumbStart, int thumbSize, bool over, bool down) override;
        int getDefaultScrollbarWidth() override { return 10; }

        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getAlertWindowMessageFont() override;
        juce::Font getAlertWindowTitleFont() override;
        void drawTooltip (juce::Graphics&, const juce::String& text, int w, int h) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
        void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
    };
}
