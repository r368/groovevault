#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "theory/Patterns.h"

namespace hm
{
    struct ClipWriter
    {
        static constexpr int ticksPerQuarter = 480;

        // One-track MIDI file. Positions are in beats, so the clip lines up with Ableton's grid at any tempo.
        static juce::MidiFile render (const std::vector<NoteEvent>& events, double lengthBeats, double bpm,
                                      int timeSigNum, int timeSigDen, const juce::String& trackName);

        // Writes to %TEMP%/GrooveVaultHarmony/<name>.mid and returns the file (or {} on failure).
        static juce::File writeTemp (const std::vector<NoteEvent>& events, double lengthBeats, double bpm,
                                     int timeSigNum, int timeSigDen, const juce::String& name);

        static juce::File tempDir();
        static void cleanOldTempFiles();
    };
}
