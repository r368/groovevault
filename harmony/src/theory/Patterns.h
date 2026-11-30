#pragma once

#include "Voicer.h"

namespace hm
{
    struct NoteEvent
    {
        double beat;      // start, in quarter notes from the clip start
        double length;    // in quarter notes
        int note;
        int velocity;     // 1..127
    };

    enum class Family { Keys, Guitar, Bass };
    Family familyOf (Instrument i);

    struct PatternContext
    {
        Chord chord;
        Instrument instrument = Instrument::Keys;
        Spread spread = Spread::Close;
        int octaveShift = 0;
        double lengthBeats = 4.0;    // how long this chord lasts
        double beatsPerBar = 4.0;
        Chord next;                  // the chord after this one (walking bass approach notes); may be invalid
        std::vector<int> previous;   // the previous chord's voicing, for smooth voice leading (may be empty)
    };

    struct PatternDef
    {
        const char* name;
        Family family;
        const char* description;
    };

    // "Block chord" is always first for every family: the chord held for its length.
    std::vector<const PatternDef*> patternsFor (Family f);
    const PatternDef* findPattern (const std::string& name, Family f);

    std::vector<NoteEvent> renderPattern (const PatternDef& p, const PatternContext& ctx);

    // A chord progression, each chord with its length in beats, rendered with one pattern.
    struct TimedChord { Chord chord; double lengthBeats; };
    std::vector<NoteEvent> renderProgression (const PatternDef& p, const std::vector<TimedChord>& chords,
                                              Instrument inst, Spread spread, int octaveShift, double beatsPerBar);
}
