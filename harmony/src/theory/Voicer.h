#pragma once

#include "Feels.h"

namespace hm
{
    enum class Instrument { Keys = 0, ElectricGuitar, AcousticGuitar, Bass, Pad };
    const char* instrumentName (Instrument i);
    constexpr int numInstruments = 5;

    struct Voicing
    {
        std::vector<int> notes;                 // MIDI notes, low to high
        bool isGuitar = false;
        std::array<int, 6> frets { -1, -1, -1, -1, -1, -1 };   // low E .. high E, -1 = muted
        int baseFret = 0;                       // lowest fretted fret (for the diagram)
    };

    // Standard tuning, low to high.
    constexpr std::array<int, 6> guitarTuning { 40, 45, 50, 55, 59, 64 };

    // Voices a chord for an instrument so it sits where that instrument really plays:
    //  Keys - left-hand bass + right-hand chord around middle C
    //  Electric/Acoustic Guitar - a real, playable 6-string grip (max 4-fret stretch, real bass note)
    //  Bass - the bass note in bass-guitar range (E1 string and up)
    //  Pad - wide strings/pad spread over three octaves
    // octaveShift moves the result by whole octaves.
    Voicing voiceChord (const Chord& c, Instrument inst, Spread spread = Spread::Close, int octaveShift = 0);

    // Same as voiceChord, but for Keys and Pad the right hand picks the inversion that moves least
    // from the previous chord's notes (smooth voice leading: common notes stay, others step).
    // Guitar, bass and Wide voicings, or an empty previous, fall back to voiceChord.
    Voicing voiceLed (const Chord& c, Instrument inst, Spread spread, int octaveShift, const std::vector<int>& previous);

    // For the bass: the root (or slash bass) placed in bass range.
    int bassNoteFor (const Chord& c, int octaveShift = 0);

    // Lay a scale out as a one-octave run (plus the octave) starting from the chord root near a register.
    std::vector<int> scaleRun (const std::vector<int>& pcs, int rootPc, Instrument inst, int octaveShift = 0);
}
