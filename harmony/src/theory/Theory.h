#pragma once

// GrooveVault Harmony: music theory core.
// Plain C++ (no JUCE) so it can be unit tested and reused anywhere.

#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

namespace hm
{
    using PcMask = std::uint16_t;   // bit n = pitch class n (0 = C) is present

    // ---------------------------------------------------------------- names
    std::string pcName (int pc, bool preferFlats = false);
    std::string noteName (int midiNote, bool preferFlats = false);   // Ableton naming: MIDI 60 = "C3"
    bool keyPrefersFlats (int rootPc, bool minorish);
    int  parsePc (const std::string& name);   // "C", "F#", "Bb" -> 0..11, -1 if bad


    // ------------------------------------------------------------- elements
    // A chord described by the building blocks that give it its feel.
    // Every chord the plugin names, suggests or detects is one of these.
    enum class Triad   : std::uint8_t { Major, Minor, Dim, Aug, Sus2, Sus4, Power };
    enum class Seventh : std::uint8_t { None, Sixth, Flat7, Maj7, Dim7 };
    enum class Ninth   : std::uint8_t { None, Nat, Flat, Sharp };
    enum class Eleventh: std::uint8_t { None, Nat, Sharp };
    enum class Thirteenth : std::uint8_t { None, Nat, Flat };

    struct Elements
    {
        Triad      triad   = Triad::Major;
        Seventh    seventh = Seventh::None;
        Ninth      ninth   = Ninth::None;
        Eleventh   eleventh = Eleventh::None;
        Thirteenth thirteenth = Thirteenth::None;
        bool       omit5   = false;   // drop the 5th (common on guitar and in jazz voicings)
        int        bassInterval = 0;  // 0 = root in the bass; otherwise semitones above root (inversion / slash bass)

        bool operator== (const Elements&) const = default;

        // Semitones above the root, ascending, extensions above the octave (9 = 14 ...).
        std::vector<int> intervals() const;
        PcMask mask (int rootPc) const;
        int complexity() const;          // used to prefer simple names
        bool hasMinorThird() const { return triad == Triad::Minor || triad == Triad::Dim; }
        bool isValid() const;
        std::string suffix() const;      // "maj7", "m9", "7(#9)", "sus4" ...
    };

    // Interval label relative to a chord root: "R", "b9", "9", "#9", "3", "11", "#11", "5", "b13", "13", "b7", "7".
    std::string degreeLabel (int semitonesFromRoot, const Elements& chordContext);

    struct Chord
    {
        int rootPc = 0;
        Elements el;
        bool valid = false;

        std::string name (bool preferFlats = false) const;   // "Cmaj9/E"
        int  bassPc() const { return (rootPc + el.bassInterval) % 12; }
        PcMask mask() const { return el.mask (rootPc); }
        std::vector<int> pcs() const;                         // pitch classes, root first
        bool operator== (const Chord& o) const { return valid == o.valid && (! valid || (rootPc == o.rootPc && el == o.el)); }
    };

    // ------------------------------------------------------------ detection
    struct Detection
    {
        Chord chord;               // best guess (valid == false when nothing is held)
        PcMask heard = 0;          // all pitch classes that are sounding
        PcMask extras = 0;         // heard notes that are not part of the named chord
        int lowestNote = -1;       // lowest sounding MIDI note (the bass)
        std::vector<Chord> alternatives;   // other readings of the same notes, best first
        bool singleNote = false;   // only one pitch class: treated as the root of a major chord
    };

    // notes: every MIDI note currently sounding, from all instruments.
    Detection detectChord (const std::vector<int>& notes);
    Detection detectChord (const std::bitset<128>& notes);

    // --------------------------------------------------------------- scales
    struct ScaleDef
    {
        const char* name;
        std::vector<int> steps;   // semitones from the root
        const char* sound;        // one-line description of the colour
        int commonness;           // lower = more common
    };
    const std::vector<ScaleDef>& scaleLibrary();

    struct ScaleMatch
    {
        const ScaleDef* scale = nullptr;
        int rootPc = 0;
        bool fitsEveryNote = true;   // contains every chord tone
        std::string label (bool flats) const;   // "C Dorian"
        std::vector<int> pcs() const;
    };

    // The chord's own home key first, then every other scale built on the chord's root that fits it.
    std::vector<ScaleMatch> scalesForChord (const Chord& c);

    // Keys (major and natural minor) that contain the chord, with its roman numeral there.
    struct KeyHome { int keyPc; bool minor; std::string numeral; };
    std::vector<KeyHome> keysContaining (const Chord& c);

    // Krumhansl-Schmuckler key guess from weighted pitch classes.
    struct KeyGuess { int keyPc = 0; bool minor = false; double confidence = 0.0; bool valid = false; };
    KeyGuess guessKey (const std::array<double, 12>& pcWeights);

    // Utility
    inline int popcount (PcMask m) { return (int) std::bitset<12> (m).count(); }
    inline int wrapPc (int n) { return ((n % 12) + 12) % 12; }
}
