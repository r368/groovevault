#pragma once

#include "HarmonyProcessor.h"
#include "ui/Widgets.h"

namespace hm
{
    // ===================================================================== Link
    // The small window of "GrooveVault Harmony Link": names the track and shows what it is sending.
    class LinkEditor final : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit LinkEditor (HarmonyProcessor&);
        ~LinkEditor() override;
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void timerCallback() override;
        HarmonyProcessor& proc;
        ui::LookAndFeel lnf;
        juce::Label nameLabel { {}, "Track name" }, roleLabel { {}, "Plays" };
        juce::TextEditor nameEdit;
        juce::ComboBox roleBox;
        juce::ToggleButton muteToggle { "Ignore this track (drums, FX)" };
        ui::KeyStrip keys;
        juce::String status;
        int linked = 0;
    };

    // ================================================================= Harmony
    // Layout (top to bottom): header, "Hearing now" + "Song key", progression strip, tabs, keyboard;
    // right column: what you drag out and how (instrument, voicing, rhythm, drag buttons).
    class HarmonyEditor final : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit HarmonyEditor (HarmonyProcessor&);
        ~HarmonyEditor() override;
        void paint (juce::Graphics&) override;
        void resized() override;

        // Used by the pages.
        HarmonyProcessor& proc;
        Chord focus() const { return proc.focusChord(); }
        Key key() const { return proc.guideKey(); }
        bool flats (const Chord& c) const;       // spelling of the chord's notes
        bool nameFlats (const Chord& c) const;   // spelling of the chord's name in the song key
        juce::String chordName (const Chord& c) const;
        juce::String notesText (const std::vector<int>& midiNotes, const Chord& c) const;
        juce::String pcsText (const std::vector<int>& pcs, bool flats) const;
        juce::String roman (const Chord& c) const;

        void select (const Chord& c, bool audition = true);
        void auditionChord (const Chord& c);
        void auditionMove (const Chord& from, const Chord& to);
        void auditionEvents (const std::vector<NoteEvent>& e, double lengthBeats);
        void dragChord (const Chord& c, juce::Component* src);
        void dragChordWith (const Chord& c, const PatternDef& p, juce::Component* src);
        void dragEvents (const std::vector<NoteEvent>& e, double lengthBeats, const juce::String& name, juce::Component* src);
        double clipBeats() const { return proc.settings.bars * proc.beatsPerBar(); }
        void showTab (int t);
        void refreshAll();
        void setNextPick (const Chord& c) { nextPick = c; refreshStrip(); }

        // The progression the "Drag progression" button makes (range and lengths from settings).
        std::vector<TimedChord> progressionChords (bool withNextPick) const;
        std::pair<std::vector<NoteEvent>, double> progressionClip (bool withNextPick) const;

        Chord selected;
        bool selectionFollowsLive = true;

        struct Page : public juce::Component
        {
            explicit Page (HarmonyEditor& e) : ed (e) {}
            virtual void refresh() = 0;
            virtual void liveUpdate() {}   // cheap refresh while notes change
            HarmonyEditor& ed;
        };

        enum Tab { tabNext = 0, tabFeels, tabBuild, tabScales, tabPatterns, tabTracks, numTabs };

    private:
        void timerCallback() override;
        void refreshNow();
        void refreshStrip();
        void refreshKeys();
        void refreshSide();
        void rebuildPatternBox();
        void showKeyMenu();

        ui::LookAndFeel lnf;
        juce::TooltipWindow tooltips { this, 600 };

        // Layout areas (computed in resized, used by paint)
        juce::Rectangle<int> headerArea, nowCard, keyCard, stripArea, sideArea, selArea;

        // Header
        juce::TextButton holdButton { "Hold" };

        // Hearing now / song key
        juce::String nowName, nowRole, nowMode, nowExtras;
        std::vector<std::pair<juce::String, juce::String>> nowTones;   // note, degree
        bool nowLive = false;
        juce::String keyName, keySub;
        double keyConfidence = 0.0;
        struct ClickArea final : public juce::Component, public juce::SettableTooltipClient
        {
            std::function<void()> onClick;
            void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
        };
        ClickArea keyClick;

        // Progression
        ui::ProgressionStrip strip;
        juce::TextButton clearButton { "Clear" };
        Chord nextPick;

        // Tabs
        juce::OwnedArray<juce::TextButton> tabButtons;
        juce::OwnedArray<Page> pages;
        int currentTab = 0;

        // Keyboard
        ui::KeyStrip keys;

        // Right column
        ui::FretDiagram fret;
        juce::ComboBox instBox, spreadBox, octBox, barsBox, patBox, rangeBox, lengthBox;
        juce::TextButton playButton { "Play" }, stopButton { "Stop" }, playProgButton { "Play" };
        juce::ToggleButton synthToggle { "Built-in sound" };
        std::unique_ptr<ui::DragButton> dragButton, dragProgButton;
        juce::String selName, selRoman, selNotes;

        int lastVersion = -1;
        juce::String lastFocusName;
        bool lastPinned = false;
        size_t lastHistorySize = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonyEditor)
    };
}
