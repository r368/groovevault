#pragma once

#include "../engine/Pattern.h"
#include <array>

namespace gv
{
    struct MidiExporter
    {
        static constexpr int ticksPerQuarter = 480;

        // Builds a type-1 MIDI file holding one loop of `pattern` at `bpm`.
        // Positions are written in beats, so the clip lines up with the DAW's bars
        // whatever tempo the groove was recorded at.
        // remap (optional): note -> note table from a DrumMap; -1 drops the note.
        static juce::MidiFile render (const Pattern& pattern, double bpm, const juce::String& trackName,
                                      const std::array<int, 128>* remap = nullptr);

        static bool writeToFile (const Pattern& pattern, double bpm, const juce::String& trackName, const juce::File& target,
                                 const std::array<int, 128>* remap = nullptr);

        // %TEMP%/GrooveVault/<name>_<bpm>bpm.mid
        static juce::File tempFileFor (const juce::String& name, double bpm);
        static juce::String safeFileName (const juce::String& name, double bpm);

        // Deletes temp exports older than 24 h.
        static void cleanOldTempFiles();
        static juce::File tempDir();
    };
}
