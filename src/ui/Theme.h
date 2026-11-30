#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gv::theme
{
    // Red Media dark theme.
    const juce::Colour bg        { 0xff121316 };
    const juce::Colour panel     { 0xff1b1d22 };
    const juce::Colour panelHi   { 0xff24272e };
    const juce::Colour outline   { 0xff2e3239 };
    const juce::Colour text      { 0xffe9eaee };
    const juce::Colour dimText   { 0xff8b909c };
    const juce::Colour accent    { 0xffe3262f };   // Red Media red
    const juce::Colour accentDim { 0xff7a1b20 };
    const juce::Colour playing   { 0xff3ddc84 };
    const juce::Colour star      { 0xffffc23d };

    class LookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, accent);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, dimText);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDim);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::TextEditor::backgroundColourId, panelHi);
            setColour (juce::TextEditor::outlineColourId, outline);
            setColour (juce::TextEditor::focusedOutlineColourId, accent);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, accent);
            setColour (juce::ToggleButton::tickDisabledColourId, dimText);
            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::ListBox::outlineColourId, outline);
            setColour (juce::Slider::thumbColourId, accent);
            setColour (juce::Slider::trackColourId, accentDim);
            setColour (juce::Slider::backgroundColourId, panelHi);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxOutlineColourId, outline);
            setColour (juce::Label::textColourId, text);
            setColour (juce::ScrollBar::thumbColourId, outline);
            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, outline);
        }
    };
}
