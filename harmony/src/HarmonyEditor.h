#pragma once

#include "HarmonyProcessor.h"
#include "ui/Widgets.h"
#include "../../src/ui/DragButton.h"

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
        gv::theme::LookAndFeel lnf;
        juce::Label nameLabel { {}, "Track name" }, roleLabel { {}, "Plays" };
        juce::TextEditor nameEdit;
        juce::ComboBox roleBox;
        juce::ToggleButton muteToggle { "Ignore this track (drums, FX)" };
        ui::KeyStrip keys;
        juce::String status;
        int linked = 0;
    };

    // ================================================================= Harmony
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
        bool flats (const Chord& c) const;
        juce::String chordName (const Chord& c) const;
        juce::String notesText (const std::vector<int>& midiNotes, const Chord& c) const;
        juce::String pcsText (const std::vector<int>& pcs, bool flats) const;

        void select (const Chord& c, bool audition = true);
        void auditionChord (const Chord& c);
        void auditionEvents (const std::vector<NoteEvent>& e, double lengthBeats);
        void dragChord (const Chord& c, juce::Component* src);
        void dragChordWith (const Chord& c, const PatternDef& p, juce::Component* src);
        void dragEvents (const std::vector<NoteEvent>& e, double lengthBeats, const juce::String& name, juce::Component* src);
        double clipBeats() const { return proc.settings.bars * proc.beatsPerBar(); }
        void showTab (int t);
        void refreshAll();

        Chord selected;
        bool selectionFollowsLive = true;

        struct Page : public juce::Component
        {
            explicit Page (HarmonyEditor& e) : ed (e) {}
            virtual void refresh() = 0;
            HarmonyEditor& ed;
        };

    private:
        void timerCallback() override;
        void refreshHeader();
        void refreshSources();
        void refreshFooter();
        void rebuildPatternBox();

        gv::theme::LookAndFeel lnf;

        // Header
        juce::Label chordLabel, chordSub, modeLabel, linkLabel;
        juce::TextButton holdButton { "Hold" };

        // Left: everything playing
        ui::KeyStrip keys;
        juce::Label playingTitle { {}, "EVERYTHING PLAYING" };
        struct SourceList;
        std::unique_ptr<SourceList> sourceList;
        juce::Label altTitle { {}, "ALSO READS AS" };
        ui::CardGrid altGrid;
        juce::Label keyLabel;
        juce::ToggleButton includeOwn { "Include this track's MIDI" };

        // Tabs
        juce::OwnedArray<juce::TextButton> tabButtons;
        juce::OwnedArray<Page> pages;
        int currentTab = 0;

        // Footer
        juce::Label selTitle, selName, selNotes;
        ui::FretDiagram fret;
        juce::Label instLabel { {}, "Instrument" }, spreadLabel { {}, "Voicing" }, octLabel { {}, "Octave" },
                    barsLabel { {}, "Length" }, patLabel { {}, "Rhythm / arpeggio" };
        juce::ComboBox instBox, spreadBox, octBox, barsBox, patBox;
        juce::TextButton playButton { "Play" }, stopButton { "Stop" };
        juce::ToggleButton synthToggle { "Built-in sound" };
        std::unique_ptr<gv::DragButton> dragButton;

        int lastVersion = -1;
        juce::String lastFocusName;
        bool lastPinned = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonyEditor)
    };
}
