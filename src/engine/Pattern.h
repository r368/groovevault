#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <vector>

namespace gv
{
    // One note event inside a loop. Times are in quarter notes (PPQ beats)
    // from the start of the loop, so a pattern is tempo-independent: playing
    // it at the host's ppq position retimes it to the host BPM automatically.
    struct PatternEvent
    {
        double beat     = 0.0;   // 0 <= beat < Pattern::lengthBeats
        bool   isNoteOn = true;
        int    note     = 36;
        int    velocity = 100;   // 1..127 (ignored for note-offs)
    };

    struct Pattern
    {
        std::vector<PatternEvent> events;   // sorted by beat, offs before ons at the same beat
        double lengthBeats = 16.0;          // loop length in quarter notes
        int    channel     = 10;            // MIDI channel 1..16 (10 = GM drums)
        int    timeSigNum  = 4;
        int    timeSigDen  = 4;
        double sourceBpm   = 120.0;         // tempo the groove was recorded at (info only)

        void sortEvents();
    };

    // Builds a looping Pattern from a MIDI file region.
    //   startBeat / lengthBeats are in quarter notes from the start of the file.
    //   drumMode: note-ons only are taken from the file, normalised to GM, and
    //             given a short fixed length so MIDI Out gets clean on/off pairs.
    //   otherwise: note lengths are kept (clipped to the region).
    //   noteMapper (optional): turns each source note into the note to store; return -1 to drop it.
    //             Defaults to GMD->GM normalisation in drum mode and no change otherwise.
    Pattern patternFromMidiFile (const juce::MidiFile& file, double startBeat, double lengthBeats,
                                 bool drumMode, int timeSigNum = 4, int timeSigDen = 4,
                                 const std::function<int (int)>& noteMapper = {});

    // Half-time / double-time.
    enum class Feel { Normal = 0, Half = 1, Double = 2 };
    double feelScale (Feel f) noexcept;          // Half = 2 (stretch), Double = 0.5 (compress)
    juce::String feelName (Feel f);

    // Stretches or compresses a pattern in time. A result shorter than a whole bar
    // (e.g. a 1-bar loop at double time) is repeated until it fills one.
    void applyFeel (Pattern& p, Feel f);

    // Total length of a MIDI file's note content in quarter notes.
    double midiFileLengthBeats (const juce::MidiFile& file);
}
