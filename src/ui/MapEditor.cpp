#include "MapEditor.h"

namespace gv
{
    MapEditor::Row::Row()
    {
        addAndMakeVisible (lane);
        note.addItem ("(not in this kit)", 1);
        for (int n = 0; n < 128; ++n)
            note.addItem (noteName (n), n + 2);
        addAndMakeVisible (note);
        extra.setTextToShowWhenEmpty ("-", theme::dimText.withAlpha (0.5f));
        extra.setInputRestrictions (60, "0123456789, ");
        addAndMakeVisible (extra);
    }

    void MapEditor::Row::resized()
    {
        auto r = getLocalBounds().reduced (0, 2);
        lane.setBounds (r.removeFromLeft (170));
        note.setBounds (r.removeFromLeft (150));
        r.removeFromLeft (8);
        extra.setBounds (r.removeFromLeft (juce::jmin (220, r.getWidth())));
    }

    MapEditor::MapEditor()
    {
        addAndMakeVisible (nameLabel);
        addAndMakeVisible (nameEditor);
        hint.setText ("For each drum, pick the note your drum VST plays it on (its manual has a MIDI note chart; Ableton naming, C1 = 36). "
                      "Add other notes the kit uses for the same drum on the right (e.g. extra hi-hat articulations). "
                      "Drums left empty fall back to the closest one (half-open hat -> open hat, Tom 4 -> Tom 3).", juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, theme::dimText);
        hint.setFont (juce::FontOptions (13.5f));
        hint.setMinimumHorizontalScale (1.0f);
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);

        for (int i = 0; i < numLanes; ++i)
        {
            auto* r = rows.add (new Row());
            r->lane.setText (laneName ((Lane) i), juce::dontSendNotification);
            rowHolder.addAndMakeVisible (r);
        }
        viewport.setViewedComponent (&rowHolder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        addAndMakeVisible (saveButton);
        saveButton.onClick = [this]
        {
            auto m = collect();
            if (m.name.trim().isEmpty())           { error = "Give the map a name."; repaint(); return; }
            if (nameIsTaken && nameIsTaken (m.name)) { error = "That name belongs to a built-in map. Pick another."; repaint(); return; }
            if (m.numMappedLanes() == 0)            { error = "Set a note for at least one drum."; repaint(); return; }
            error.clear();
            if (onSave) onSave (m);
        };
        addAndMakeVisible (cancelButton);
        cancelButton.onClick = [this] { if (onCancel) onCancel(); };
    }

    void MapEditor::edit (const DrumMap& start, bool isNew)
    {
        error.clear();
        nameEditor.setText (isNew ? juce::String ("My drum map") : start.name, false);
        for (int i = 0; i < numLanes; ++i)
        {
            const auto& notes = start[(Lane) i];
            auto* r = rows[i];
            r->note.setSelectedId (notes.empty() ? 1 : notes.front() + 2, juce::dontSendNotification);
            juce::StringArray rest;
            for (size_t k = 1; k < notes.size(); ++k) rest.add (juce::String (notes[k]));
            r->extra.setText (rest.joinIntoString (", "), false);
        }
        repaint();
    }

    DrumMap MapEditor::collect() const
    {
        DrumMap m;
        m.name = nameEditor.getText().trim();
        m.origin = "Custom";
        for (int i = 0; i < numLanes; ++i)
        {
            auto* r = rows[i];
            auto& v = m[(Lane) i];
            if (r->note.getSelectedId() > 1)
                v.push_back (r->note.getSelectedId() - 2);
            juce::StringArray extra;
            extra.addTokens (r->extra.getText(), ", ", "");
            extra.removeEmptyStrings();
            for (auto& e : extra)
            {
                const int n = e.getIntValue();
                if (juce::isPositiveAndBelow (n, 128) && std::find (v.begin(), v.end(), n) == v.end())
                    v.push_back (n);
            }
        }
        return m;
    }

    void MapEditor::paint (juce::Graphics& g)
    {
        g.fillAll (theme::bg);
        g.setColour (theme::accent);
        g.drawRect (getLocalBounds(), 2);
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("Drum map editor", getLocalBounds().reduced (16, 10).removeFromTop (26), juce::Justification::centredLeft);

        if (error.isNotEmpty())
        {
            g.setColour (theme::accent);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (error, saveButton.getBounds().withX (16).withRight (cancelButton.getX() - 10),
                        juce::Justification::centredLeft, true);
        }

        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (12.0f));
        auto h = viewport.getBounds().withHeight (18).translated (0, -20);
        g.drawText ("Drum", h.removeFromLeft (170), juce::Justification::centredLeft);
        g.drawText ("Note your VST uses", h.removeFromLeft (158), juce::Justification::centredLeft);
        g.drawText ("Also recognise (optional)", h, juce::Justification::centredLeft);
    }

    void MapEditor::resized()
    {
        auto r = getLocalBounds().reduced (16, 10);
        r.removeFromTop (30);
        auto nameRow = r.removeFromTop (28);
        nameLabel.setBounds (nameRow.removeFromLeft (80));
        nameEditor.setBounds (nameRow.removeFromLeft (300));
        r.removeFromTop (4);
        hint.setBounds (r.removeFromTop (44));
        r.removeFromTop (24);

        auto buttons = r.removeFromBottom (32);
        saveButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        cancelButton.setBounds (buttons.removeFromRight (90));
        r.removeFromBottom (8);

        viewport.setBounds (r);
        const int w = r.getWidth() - viewport.getScrollBarThickness();
        rowHolder.setSize (w, numLanes * 30);
        for (int i = 0; i < rows.size(); ++i)
            rows[i]->setBounds (0, i * 30, w, 30);
    }
}
