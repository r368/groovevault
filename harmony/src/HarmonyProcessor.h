#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "bus/HarmonyBus.h"
#include "theory/ChordTracker.h"
#include "theory/Guide.h"
#include "theory/Patterns.h"
#include "../../src/engine/PolySynth.h"

#ifndef HM_LINK
 #define HM_LINK 0
#endif

namespace hm
{
    // Tracks held notes from a MIDI stream, including the sustain pedal. Audio thread only.
    struct NoteHolder
    {
        std::bitset<128> keys, sustained;
        bool pedal = false;

        void handle (const juce::MidiMessage& m)
        {
            if (m.isNoteOn())       { keys.set ((size_t) m.getNoteNumber()); sustained.reset ((size_t) m.getNoteNumber()); }
            else if (m.isNoteOff()) { keys.reset ((size_t) m.getNoteNumber()); if (pedal) sustained.set ((size_t) m.getNoteNumber()); }
            else if (m.isSustainPedalOn())  pedal = true;
            else if (m.isSustainPedalOff()) { pedal = false; sustained.reset(); }
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { keys.reset(); sustained.reset(); pedal = false; }
        }
        std::bitset<128> sounding() const { return keys | sustained; }
    };

    struct HostInfo
    {
        std::atomic<bool>   hasHost { false };
        std::atomic<bool>   playing { false };
        std::atomic<double> bpm { 120.0 };
        std::atomic<int>    num { 4 }, den { 4 };
        std::atomic<double> ppq { 0.0 };
    };

    // What the analyzer shows: one row per instrument that is sending notes.
    struct LiveSource
    {
        juce::String name;
        SourceRole role = SourceRole::Auto;
        juce::uint32 colour = 0;
        bool muted = false;
        bool isThisTrack = false;
        std::bitset<128> notes;
    };

    class HarmonyProcessor final : public juce::AudioProcessor, private juce::Timer
    {
    public:
        HarmonyProcessor();
        ~HarmonyProcessor() override;

        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using AudioProcessor::processBlock;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }
        const juce::String getName() const override { return JucePlugin_Name; }
        bool acceptsMidi() const override  { return true; }
        bool producesMidi() const override { return true; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;
        void updateTrackProperties (const TrackProperties&) override;

        const HostInfo& host() const noexcept { return hostInfo; }
        HarmonyBus& getBus() noexcept { return bus; }
        std::bitset<128> ownNotes() const noexcept;

        // ---------------- Link side ----------------
        int linkSlot() const noexcept { return slot; }
        juce::String sourceName() const { return name; }
        void setSourceName (const juce::String& n);
        SourceRole sourceRole() const noexcept { return role; }
        void setSourceRole (SourceRole r);
        bool isSourceMuted() const noexcept { return muted; }
        void setSourceMuted (bool m);
        juce::uint32 sourceColour() const noexcept { return colour; }
        bool nameFromHost() const noexcept { return hostNamed; }

        // ---------------- Analyzer side (message thread) ----------------
        struct Settings
        {
            int instrument = (int) Instrument::Keys;
            int spread = (int) Spread::Close;
            int octave = 0;
            int bars = 1;
            int feel = 0;
            Elements built;               // the chord in the Build tab (root comes from the focus chord)
            juce::String keysPattern { "Block chord" }, guitarPattern { "Block chord" }, bassPattern { "Block chord" };
            bool includeThisTrack = true;
            bool previewSynth = true, previewMidiOut = true;
            int tab = 0;
            bool builtTouched = false;   // the Build tab follows the playing chord until you change something
            int keyMode = -1;            // -1 = detect the song key, else tonicPc + 12 * minor
            int direction = 0;           // hm::Direction for "Try next"
            bool guideColour = true;     // allow chords from outside the key
            bool guideSevenths = true;
            int progRange = 8;           // how many chords "Drag progression" takes (0 = all)
            int progLength = 1;          // 1 as played, 2 one bar each, 3 two bars, 4 half bar
        };
        Settings settings;

        const juce::Array<LiveSource>& liveSources() const noexcept { return sources; }
        const Detection& liveDetection() const noexcept { return detection; }
        ChordTracker& tracker() noexcept { return chordTracker; }
        KeyGuess songKey() const
        {
            std::vector<Chord> chords;
            for (auto& h : chordTracker.history()) chords.push_back (h.chord);
            const auto byChords = guessKeyFromChords (chords, chordTracker.keyWeights());
            return byChords.valid ? byChords : guessKey (chordTracker.keyWeights());
        }
        // The key the guide works in: the one you set, or the detected one.
        Key guideKey() const
        {
            if (settings.keyMode >= 0) return Key { settings.keyMode % 12, settings.keyMode >= 12 };
            return keyFromGuess (songKey(), focusChord());
        }

        // The chord everything is built from: the live chord, unless one is pinned.
        Chord focusChord() const;
        bool isPinned() const noexcept { return pinned.valid; }
        void pin (const Chord& c) { pinned = c; ++uiVersion; }
        void unpin() { pinned = {}; ++uiVersion; }
        Chord lastLiveChord() const noexcept { return lastLive; }

        juce::String& patternFor (Family f);
        const PatternDef& currentPattern();

        // Builds the events for a chord with the current instrument settings.
        std::vector<NoteEvent> eventsFor (const Chord& c, const PatternDef& p, double lengthBeats) const;
        double beatsPerBar() const;

        // Plays events through the built-in synth (and MIDI out). Message thread.
        void preview (std::vector<NoteEvent> events, double lengthBeats);
        void stopPreview();

        int getUiVersion() const noexcept { return uiVersion; }

    private:
        void timerCallback() override;
        void analyse();

        HostInfo hostInfo;
        HarmonyBus bus;
        NoteHolder holder;
        std::atomic<std::uint64_t> ownLo { 0 }, ownHi { 0 };

        // Link
        int slot = -1;
        juce::String name;
        SourceRole role = SourceRole::Auto;
        bool muted = false, hostNamed = false;
        juce::uint32 colour = 0;

        // Analyzer
        juce::Array<LiveSource> sources;
        Detection detection;
        ChordTracker chordTracker;
        Chord pinned, lastLive;
        int uiVersion = 0;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // guards async callbacks (message thread only)

        // Preview player
        gv::PolySynth synth;
        juce::SpinLock previewLock;
        struct ActiveEvent { juce::int64 onSample, offSample; int note, vel; bool started = false, ended = false; };
        std::vector<ActiveEvent> pendingActive, active;
        bool previewPending = false;
        juce::int64 previewPos = 0;
        double sampleRate = 44100.0;
        std::atomic<bool> previewToMidi { true }, previewToSynth { true };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonyProcessor)
    };
}
