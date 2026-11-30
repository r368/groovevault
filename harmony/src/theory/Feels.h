#pragma once

#include "Theory.h"
#include <optional>

namespace hm
{
    // Turns "maj9", "m7b5", "7(#9)", "" ... back into Elements. Every name the plugin prints parses.
    std::optional<Elements> parseSuffix (const std::string& suffix);
    std::optional<Chord> parseChord (const std::string& name);   // "F#m7/A"

    enum class Spread { Close = 0, Open = 1, Wide = 2 };

    // --------------------------------------------------------------- feels
    struct Variation
    {
        std::string suffix;   // chord on the same root, e.g. "maj9"
        std::string why;      // what it does to the sound
    };

    struct Ingredient
    {
        std::string option;   // matches ElementOption::label
        std::string why;
    };

    struct Feel
    {
        std::string name;
        std::string blurb;
        std::uint32_t colour;         // ARGB
        std::vector<Variation> variations;
        std::vector<Ingredient> ingredients;   // the elements that create this feel
        Spread spread = Spread::Close;
        std::string guitarPattern, bassPattern, keysPattern;   // names from Patterns.h
    };

    const std::vector<Feel>& feelLibrary();

    // Chords on the chord's own root for a feel. If the current chord is already
    // one of them it is still listed (marked by the UI).
    std::vector<Chord> variationsFor (const Feel& f, const Chord& current);

    // Which feels a chord already belongs to (for tagging the live chord).
    std::vector<int> feelsOf (const Chord& c);

    // --------------------------------------------------------- the builder
    enum class ElementGroup { Base, Seventh, Ninth, Eleventh, Thirteenth, Bass };

    struct ElementOption
    {
        ElementGroup group;
        std::string label;
        std::string description;
    };

    const std::vector<ElementOption>& elementOptions();
    const char* groupName (ElementGroup g);

    bool optionIsOn (const ElementOption& o, const Elements& e);
    // Applies the option and repairs anything it clashes with (e.g. a minor 3rd drops a #9).
    Elements applyOption (const ElementOption& o, Elements e);
    // True if the option can be combined with the rest without dropping anything.
    bool optionFits (const ElementOption& o, const Elements& e);
}
