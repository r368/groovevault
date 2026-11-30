#pragma once

// "What comes next": ranks next chords using harmony theory, steered by the direction you pick.
//
// What it weighs for every candidate:
//  - Chord function in the song key: tonic (rest), predominant (moving away), dominant (pull home).
//    Music usually flows T -> PD -> D -> T; the guide knows which step each move is.
//  - How common the move is in popular music (a built-in table of degree-to-degree moves).
//  - Voice leading: how many notes the two chords share and how far the other notes have to move.
//    Chords a third apart share two notes ("the rule of thirds" of chord substitution).
//  - Tension: function, notes outside the key, tritones and b9s.
//  - Brightness: where the chord's notes sit on the circle of fifths compared with the key.
//  - Colour moves beyond the key: borrowed chords (modal interchange), secondary dominants,
//    tritone substitutes, chromatic mediants, and the Neo-Riemannian P/R/L moves.

#include "Theory.h"

namespace hm
{
    struct Key
    {
        int tonicPc = 0;
        bool minor = false;
        bool operator== (const Key&) const = default;
        std::string name (bool flatsOverride = false) const;
        PcMask scaleMask() const;   // natural major / natural minor
    };

    enum class Function { Tonic, Predominant, Dominant, Colour };
    const char* functionName (Function f);

    // Roman numeral of a chord in a key: "IV", "vi7", "bVII", "V7/vi", "bII7"...
    std::string romanNumeral (const Chord& c, const Key& k);
    Function functionOf (const Chord& c, const Key& k);

    // 0 = fully at rest, 1 = maximum tension (in the context of the key).
    double tensionOf (const Chord& c, const Key& k);
    // Negative = darker than the key's home chord, positive = brighter.
    double brightnessOf (const Chord& c, const Key& k);

    // Voice leading between two chords' pitch classes.
    int sharedNotes (const Chord& a, const Chord& b);
    int voiceMotion (const Chord& from, const Chord& to);   // total semitones the notes move (smallest way)

    enum class Direction { Natural = 0, Home, Tension, Lift, Darker, Smooth, Surprise, Count };
    const char* directionName (Direction d);
    const char* directionHint (Direction d);

    struct Suggestion
    {
        Chord chord;
        std::string roman;
        std::string kind;     // "In key", "Borrowed", "Secondary dominant", "Tritone sub", "Chromatic mediant", "Neo-Riemannian"
        std::string why;      // one plain sentence
        Function function = Function::Tonic;
        double tension = 0.0;
        double brightness = 0.0;
        int shared = 0;
        int motion = 0;
        double score = 0.0;
    };

    struct GuideOptions
    {
        Direction direction = Direction::Natural;
        bool allowColour = true;     // borrowed, secondary, chromatic moves
        bool sevenths = true;        // offer 7th-chord versions of in-key chords
        int count = 8;
    };

    std::vector<Suggestion> suggestNext (const Chord& current, const Key& key, const GuideOptions& opt,
                                         const std::vector<Chord>& recent = {});

    // Key from what has been heard (falls back to the chord's own key).
    Key keyFromGuess (const KeyGuess& g, const Chord& fallback);

    // Key from the chords played, the way a musician hears it: which key holds the most of them,
    // which chord keeps coming back as "home", and where the cadences (G7 -> C) land.
    // The newest chords count most. noteWeights (from the tracker) break ties. Needs 2+ chords.
    KeyGuess guessKeyFromChords (const std::vector<Chord>& chords, const std::array<double, 12>& noteWeights);
}
