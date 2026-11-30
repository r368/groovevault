#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Pattern.h"

namespace gv
{
    // Turns a drum audio loop into MIDI: finds the hits, sorts them into kick, snare,
    // closed hat and open hat by where their energy sits, works out the tempo, and snaps
    // the hits to a 16th-note grid. Runs offline on the message thread (a few ms per second
    // of audio); nothing here touches the audio thread.
    //
    // It splits the sound into three bands (low = kick, mid = snare body, high = hats and
    // snare noise), finds sudden energy jumps in each, and drops jumps that are just one
    // drum bleeding into another band. Toms and cymbals aren't separated: a crash reads
    // as an open hat.
    class AudioToMidi
    {
    public:
        enum Drum { Kick = 0, Snare, ClosedHat, OpenHat, numDrums };
        static int gmNoteFor (Drum d) noexcept;          // 36, 38, 42, 46
        static juce::String drumName (Drum d);

        struct Settings
        {
            double bpm         = 0.0;   // 0 = detect
            double tempoHint   = 0.0;   // e.g. the DAW's tempo: used if the loop is a whole number of bars at it
            bool   quantise    = true;  // snap to 16ths
            float  sensitivity = 0.5f;  // 0 = only clear hits, 1 = catch quiet ghost notes too
            bool   beatOneAtFirstHit = true;   // skip a short silence at the start of the file
        };

        struct Hit
        {
            double seconds  = 0.0;   // in the audio
            double beat     = 0.0;   // from the first downbeat (quantised if asked)
            Drum   drum     = Kick;
            int    velocity = 100;
        };

        struct Result
        {
            std::vector<Hit> hits;
            double bpm = 120.0;
            bool   bpmDetected = false;
            double startSeconds = 0.0;   // where beat 0 is in the audio
            int    bars = 1;
            std::array<int, numDrums> counts {};

            Pattern toPattern() const;                       // GM notes, loop of `bars` bars
            juce::MidiFile toMidiFile() const;               // channel 10, with tempo
            juce::String summary() const;                    // "92 BPM, 2 bars: 8 kick, 8 snare, 16 hat"
        };

        static Result transcribe (const juce::AudioBuffer<float>& audio, double sampleRate, const Settings& s);

        // Tempo from onset spacing and loop length (exposed for tests).
        static double estimateTempo (const std::vector<float>& onsetStrength, double framesPerSecond, double durationSeconds,
                                     double tempoHint = 0.0);

        static constexpr double maxSeconds = 120.0;   // longer files are cut to this
    };
}
