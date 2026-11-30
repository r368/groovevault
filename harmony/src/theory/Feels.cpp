#include "Feels.h"
#include <cctype>
#include <algorithm>
#include <map>

namespace hm
{
    // ======================================================== suffix parsing
    namespace
    {
        const std::map<std::string, Elements>& suffixTable()
        {
            static const std::map<std::string, Elements> table = []
            {
                std::map<std::string, Elements> m;
                for (int t = 0; t <= (int) Triad::Power; ++t)
                 for (int s = 0; s <= (int) Seventh::Dim7; ++s)
                  for (int n = 0; n <= (int) Ninth::Sharp; ++n)
                   for (int e = 0; e <= (int) Eleventh::Sharp; ++e)
                    for (int h = 0; h <= (int) Thirteenth::Flat; ++h)
                    {
                        Elements el;
                        el.triad = (Triad) t; el.seventh = (Seventh) s; el.ninth = (Ninth) n;
                        el.eleventh = (Eleventh) e; el.thirteenth = (Thirteenth) h;
                        if (! el.isValid()) continue;
                        auto key = el.suffix();
                        auto it = m.find (key);
                        if (it == m.end() || el.complexity() < it->second.complexity())
                            m[key] = el;
                    }
                // Common spellings people type.
                auto alias = [&] (const char* a, const char* b) { if (m.count (b)) m[a] = m[b]; };
                alias ("maj", ""); alias ("M", ""); alias ("min", "m"); alias ("-", "m");
                alias ("M7", "maj7"); alias ("min7", "m7"); alias ("-7", "m7"); alias ("dom7", "7");
                alias ("o", "dim"); alias ("o7", "dim7"); alias ("ø", "m7b5"); alias ("ø7", "m7b5");
                alias ("+", "aug"); alias ("sus", "sus4"); alias ("madd9", "m(add9)"); alias ("7#9", "7(#9)");
                alias ("7b9", "7(b9)"); alias ("maj7#11", "maj7(#11)"); alias ("mMaj7", "m(maj7)");
                return m;
            }();
            return table;
        }
    }

    std::optional<Elements> parseSuffix (const std::string& suffix)
    {
        const auto& t = suffixTable();
        auto it = t.find (suffix);
        if (it == t.end()) return std::nullopt;
        return it->second;
    }

    std::optional<Chord> parseChord (const std::string& name)
    {
        if (name.empty()) return std::nullopt;
        size_t i = 1;
        while (i < name.size() && (name[i] == '#' || name[i] == 'b')) ++i;
        // "Cb" vs "C" + "b..." is not an issue: no suffix starts with a lowercase b.
        const int root = parsePc (name.substr (0, i));
        if (root < 0) return std::nullopt;

        auto rest = name.substr (i);
        int bassPc = -1;
        const auto slash = rest.rfind ('/');
        if (slash != std::string::npos && slash + 1 < rest.size() && std::isupper ((unsigned char) rest[slash + 1]))
        {
            bassPc = parsePc (rest.substr (slash + 1));
            if (bassPc < 0) return std::nullopt;
            rest = rest.substr (0, slash);
        }
        auto el = parseSuffix (rest);
        if (! el) return std::nullopt;
        Chord c;
        c.valid = true;
        c.rootPc = root;
        c.el = *el;
        if (bassPc >= 0) c.el.bassInterval = wrapPc (bassPc - root);
        return c;
    }

    // ================================================================= feels
    const std::vector<Feel>& feelLibrary()
    {
        static const std::vector<Feel> feels {
            { "Happy", "Bright, open, feel-good. Major 3rd on top, nothing that rubs.", 0xffffc23d,
              { { "", "Plain major: strong and simple" },
                { "add9", "Pop sparkle without going jazzy" },
                { "6", "Sweet, vintage, a little Motown" },
                { "6/9", "Happy with a smile, gospel-pop ending chord" },
                { "sus2", "Airy and open, no 3rd at all" } },
              { { "Major 3rd", "The major 3rd is what makes it sound happy" },
                { "9", "Adds shine without darkness" },
                { "6th", "Sweet and retro" },
                { "Root", "Root in the bass keeps it grounded" } },
              Spread::Close, "Pop strum D-D-U-U-D-U", "Root 8ths", "Pulse 8ths" },

            { "Dreamy", "Floating, soft, film-like. Major 7ths and the #11 do the work.", 0xff8fb8ff,
              { { "maj7", "The soft shimmer of a major 7th" },
                { "maj9", "Even lusher: 7th plus 9th" },
                { "maj7(#11)", "Lydian float, the classic film sound" },
                { "add9", "Open and gentle, spread it wide" },
                { "maj13", "Everything on: a full warm cloud" } },
              { { "maj7", "The half-step rub with the root gives the shimmer" },
                { "9", "Adds air on top" },
                { "#11", "The Lydian note: makes it float" },
                { "3rd", "3rd in the bass softens the landing" } },
              Spread::Wide, "Arp up 16ths (ambient)", "Whole notes", "Broken ballad" },

            { "Sad", "Minor and emotional. The minor 3rd carries it, 9ths make it ache.", 0xff6f8fb0,
              { { "m", "Plain minor: honest and sad" },
                { "m(add9)", "Minor with a tear in its eye" },
                { "m7", "Mellow, reflective" },
                { "m9", "Soulful, R&B heartbreak" },
                { "m11", "Deep and spacious, neo-soul" } },
              { { "Minor 3rd", "The minor 3rd is the sad note" },
                { "9", "A 9th on minor sounds like longing" },
                { "b7", "Softens minor into mellow" },
                { "5th", "5th in the bass makes it feel suspended in grief" } },
              Spread::Open, "Broken ballad 8ths", "Whole notes", "Broken ballad" },

            { "Dark", "Tense, uneasy, horror or drill. Diminished and b5/b9 sounds.", 0xff9b4dff,
              { { "dim", "Unstable, wants to move" },
                { "m7b5", "Half-diminished: dark and searching" },
                { "dim7", "Full tension, old-school horror" },
                { "m(maj7)", "Spy-movie / villain chord" },
                { "m7(b9)", "Phrygian darkness, trap and metal" },
                { "aug", "Eerie, unresolved" } },
              { { "Minor 3rd", "Minor base for darkness" },
                { "Diminished", "The b5 adds the tension" },
                { "b9", "Half-step above the root: menacing" },
                { "maj7", "maj7 on a minor chord sounds sinister" } },
              Spread::Close, "Power 8ths (palm mute)", "Pedal 16ths", "Pulse 8ths" },

            { "Bluesy", "Funk, blues, rock and gospel grit. The b7 is the key.", 0xffff7a3d,
              { { "7", "The blues dominant" },
                { "9", "Funky dominant, James Brown" },
                { "13", "Fat, gospel and funk horn chord" },
                { "7(#9)", "The Hendrix chord: major and minor at once" },
                { "7sus4", "Soul and gospel suspense" } },
              { { "b7", "The flat 7 gives the blues tension" },
                { "#9", "Rubs against the 3rd for grit" },
                { "13", "Brassy, funky top" },
                { "Major 3rd", "Keep the major 3rd under the b7" } },
              Spread::Close, "Funk chops 16ths", "Funk 16ths", "Pulse 8ths" },

            { "Jazzy", "Smooth, sophisticated, lo-fi. Stacked 7ths and 9ths.", 0xff3ddc84,
              { { "maj9", "Smooth and expensive" },
                { "m9", "Lo-fi minor staple" },
                { "13", "Classic jazz dominant" },
                { "7(b9)", "Dominant that pulls hard to the next chord" },
                { "6/9", "Jazz ending chord" },
                { "m11", "Modern, open minor" } },
              { { "maj7", "The jazz colour on major chords" },
                { "9", "Almost always on in jazz" },
                { "13", "Top colour on dominants" },
                { "b9", "Altered pull on dominants" } },
              Spread::Open, "Broken ballad 8ths", "Walking quarters", "Broken ballad" },

            { "Open", "Neither happy nor sad. Suspended chords leave space.", 0xff4dd6e3,
              { { "sus2", "Bright and open" },
                { "sus4", "Wants to resolve, classic rock" },
                { "7sus4", "Soul suspense" },
                { "9sus4", "Gospel and neo-soul pad" },
                { "5", "Just root and 5th" } },
              { { "Sus2", "Replaces the 3rd with the 2nd" },
                { "Sus4", "Replaces the 3rd with the 4th" },
                { "b7", "Adds soul to a sus" },
                { "5th", "5th in the bass keeps it floating" } },
              Spread::Open, "Arp up-down 8ths", "Root-5th", "Pulse 8ths" },

            { "Epic", "Big, powerful, anthem and rock. Fewer notes, more weight.", 0xffe3262f,
              { { "5", "Power chord" },
                { "", "Big major, voice it wide" },
                { "sus4", "Heroic suspense" },
                { "sus2", "Modern rock shimmer" },
                { "add9", "Arena-rock sparkle" } },
              { { "Power (no 3rd)", "No 3rd = big and neutral" },
                { "Root", "Root in the bass, doubled" },
                { "Sus4", "Builds tension before the drop" } },
              Spread::Wide, "Power 8ths (palm mute)", "Octave pump 8ths", "Block whole notes" },

            { "Neo-Soul", "Gospel and neo-soul. Lush extensions and sus colours.", 0xffd16bff,
              { { "maj9", "Warm and rich" },
                { "m11", "The neo-soul minor" },
                { "9sus4", "Gospel pad, resolves anywhere" },
                { "13", "Church dominant" },
                { "7(b9)", "Passing tension" },
                { "maj7(#11)", "Smooth lift" } },
              { { "9", "Always on" },
                { "11", "On minor chords" },
                { "13", "On dominants" },
                { "Sus4", "Gospel sus colour" } },
              Spread::Open, "Broken ballad 8ths", "Root-5th-octave", "Broken ballad" },

            { "Cinematic", "Mysterious and unresolved. Augmented and minor-major colours.", 0xff7ad0b0,
              { { "aug", "Floating, unresolved" },
                { "maj7#5", "Bright mystery" },
                { "m(maj9)", "Noir and suspense" },
                { "add#11", "Lydian magic without the 7th" },
                { "m6", "Bittersweet, classic film" },
                { "m(add9)", "Wide and emotional" } },
              { { "Augmented", "Raised 5th: nothing settles" },
                { "#11", "Magic Lydian note" },
                { "maj7", "maj7 on minor: mystery" },
                { "6th", "Bittersweet on minor" } },
              Spread::Wide, "Arp up 16ths (ambient)", "Whole notes", "Broken ballad" },
        };
        return feels;
    }

    std::vector<Chord> variationsFor (const Feel& f, const Chord& current)
    {
        std::vector<Chord> out;
        if (! current.valid) return out;
        for (const auto& v : f.variations)
        {
            if (auto el = parseSuffix (v.suffix))
            {
                Chord c;
                c.valid = true;
                c.rootPc = current.rootPc;
                c.el = *el;
                out.push_back (c);
            }
        }
        return out;
    }

    std::vector<int> feelsOf (const Chord& c)
    {
        std::vector<int> out;
        if (! c.valid) return out;
        Elements e = c.el; e.bassInterval = 0; e.omit5 = false;
        const auto& lib = feelLibrary();
        for (int i = 0; i < (int) lib.size(); ++i)
            for (const auto& v : lib[(size_t) i].variations)
                if (auto el = parseSuffix (v.suffix); el && *el == e)
                {
                    out.push_back (i);
                    break;
                }
        return out;
    }

    // =============================================================== builder
    const std::vector<ElementOption>& elementOptions()
    {
        static const std::vector<ElementOption> opts {
            { ElementGroup::Base, "Major 3rd", "Happy, bright, settled" },
            { ElementGroup::Base, "Minor 3rd", "Sad, serious, soulful" },
            { ElementGroup::Base, "Sus2", "No 3rd, the 2nd instead: open and modern" },
            { ElementGroup::Base, "Sus4", "No 3rd, the 4th instead: wants to resolve" },
            { ElementGroup::Base, "Diminished", "Minor 3rd and b5: tense and unstable" },
            { ElementGroup::Base, "Augmented", "Major 3rd and #5: eerie, floating" },
            { ElementGroup::Base, "Power (no 3rd)", "Root and 5th only: big and neutral" },

            { ElementGroup::Seventh, "No 7th", "Simple triad" },
            { ElementGroup::Seventh, "6th", "Sweet and vintage" },
            { ElementGroup::Seventh, "b7", "Bluesy, soulful, wants to move" },
            { ElementGroup::Seventh, "maj7", "Soft shimmer, dreamy or jazzy" },
            { ElementGroup::Seventh, "dim7", "Full diminished tension" },

            { ElementGroup::Ninth, "No 9", "" },
            { ElementGroup::Ninth, "9", "Adds air and richness" },
            { ElementGroup::Ninth, "b9", "Dark, menacing pull" },
            { ElementGroup::Ninth, "#9", "Gritty blues/rock (Hendrix)" },

            { ElementGroup::Eleventh, "No 11", "" },
            { ElementGroup::Eleventh, "11", "Open, modern (best on minor and sus)" },
            { ElementGroup::Eleventh, "#11", "Lydian magic, floating" },

            { ElementGroup::Thirteenth, "No 13", "" },
            { ElementGroup::Thirteenth, "13", "Fat, brassy top (needs a 7th)" },
            { ElementGroup::Thirteenth, "b13", "Dark, cinematic tension (needs a 7th)" },

            { ElementGroup::Bass, "Root", "Root in the bass: solid" },
            { ElementGroup::Bass, "3rd", "3rd in the bass: smooth, moving" },
            { ElementGroup::Bass, "5th", "5th in the bass: suspended, floating" },
            { ElementGroup::Bass, "7th", "7th in the bass: falling, emotional" },
        };
        return opts;
    }

    const char* groupName (ElementGroup g)
    {
        switch (g)
        {
            case ElementGroup::Base:       return "Base";
            case ElementGroup::Seventh:    return "7th";
            case ElementGroup::Ninth:      return "9th";
            case ElementGroup::Eleventh:   return "11th";
            case ElementGroup::Thirteenth: return "13th";
            case ElementGroup::Bass:       return "Bass note";
        }
        return "";
    }

    namespace
    {
        int thirdInterval (const Elements& e)
        {
            switch (e.triad)
            {
                case Triad::Major: case Triad::Aug: return 4;
                case Triad::Minor: case Triad::Dim: return 3;
                case Triad::Sus2: return 2;
                case Triad::Sus4: return 5;
                case Triad::Power: return -1;
            }
            return -1;
        }
        int fifthInterval (const Elements& e)
        {
            if (e.triad == Triad::Dim) return 6;
            if (e.triad == Triad::Aug) return 8;
            return 7;
        }
        int seventhInterval (const Elements& e)
        {
            switch (e.seventh)
            {
                case Seventh::Flat7: return 10;
                case Seventh::Maj7:  return 11;
                case Seventh::Sixth: case Seventh::Dim7: return 9;
                case Seventh::None: return -1;
            }
            return -1;
        }

        int bassFor (const std::string& label, const Elements& e)
        {
            if (label == "3rd") return thirdInterval (e);
            if (label == "5th") return fifthInterval (e);
            if (label == "7th") return seventhInterval (e);
            return 0;
        }

        Elements setOption (const ElementOption& o, Elements e)
        {
            const auto& l = o.label;
            switch (o.group)
            {
                case ElementGroup::Base:
                    e.triad = l == "Major 3rd" ? Triad::Major : l == "Minor 3rd" ? Triad::Minor : l == "Sus2" ? Triad::Sus2
                            : l == "Sus4" ? Triad::Sus4 : l == "Diminished" ? Triad::Dim : l == "Augmented" ? Triad::Aug : Triad::Power;
                    break;
                case ElementGroup::Seventh:
                    e.seventh = l == "6th" ? Seventh::Sixth : l == "b7" ? Seventh::Flat7 : l == "maj7" ? Seventh::Maj7
                              : l == "dim7" ? Seventh::Dim7 : Seventh::None;
                    break;
                case ElementGroup::Ninth:
                    e.ninth = l == "9" ? Ninth::Nat : l == "b9" ? Ninth::Flat : l == "#9" ? Ninth::Sharp : Ninth::None;
                    break;
                case ElementGroup::Eleventh:
                    e.eleventh = l == "11" ? Eleventh::Nat : l == "#11" ? Eleventh::Sharp : Eleventh::None;
                    break;
                case ElementGroup::Thirteenth:
                    e.thirteenth = l == "13" ? Thirteenth::Nat : l == "b13" ? Thirteenth::Flat : Thirteenth::None;
                    break;
                case ElementGroup::Bass:
                    e.bassInterval = std::max (0, bassFor (l, e));
                    break;
            }
            return e;
        }
    }

    bool optionIsOn (const ElementOption& o, const Elements& e)
    {
        Elements probe = setOption (o, e);
        if (o.group == ElementGroup::Bass)
        {
            const int b = bassFor (o.label, e);
            return b >= 0 && e.bassInterval == b;
        }
        return probe == e;
    }

    bool optionFits (const ElementOption& o, const Elements& e)
    {
        if (o.group == ElementGroup::Bass)
            return bassFor (o.label, e) >= 0;
        auto probe = setOption (o, e);
        probe.bassInterval = 0;
        return probe.isValid();
    }

    Elements applyOption (const ElementOption& o, Elements e)
    {
        const int oldBass = e.bassInterval;
        // Remember which chord tone was in the bass so it can follow a quality change.
        std::string bassRole = "Root";
        if (oldBass != 0)
        {
            if (oldBass == thirdInterval (e)) bassRole = "3rd";
            else if (oldBass == fifthInterval (e)) bassRole = "5th";
            else if (oldBass == seventhInterval (e)) bassRole = "7th";
        }

        e = setOption (o, e);
        if (o.group == ElementGroup::Bass)
            return e;

        // Some combinations make the 7th compulsory (a 13 needs one) or impossible.
        if (o.group == ElementGroup::Thirteenth && e.thirteenth != Thirteenth::None
            && e.seventh != Seventh::Flat7 && e.seventh != Seventh::Maj7)
            e.seventh = Seventh::Flat7;
        if (o.group == ElementGroup::Seventh && e.seventh == Seventh::Dim7) e.triad = Triad::Dim;
        if (o.group == ElementGroup::Base && e.triad != Triad::Dim && e.seventh == Seventh::Dim7) e.seventh = Seventh::Flat7;
        if (o.group == ElementGroup::Base && e.triad == Triad::Power)
        {
            e.seventh = Seventh::None; e.ninth = Ninth::None; e.eleventh = Eleventh::None; e.thirteenth = Thirteenth::None;
        }
        if ((o.group == ElementGroup::Ninth && (e.ninth == Ninth::Flat || e.ninth == Ninth::Sharp))
            && e.seventh != Seventh::Flat7 && e.seventh != Seventh::Maj7)
            e.seventh = Seventh::Flat7;
        if (e.triad == Triad::Power && o.group != ElementGroup::Base)
            e.triad = Triad::Major;
        e.omit5 = false;

        // Repair: drop the other colours one by one until the chord is legal.
        e.bassInterval = 0;
        auto tryFix = [&] (auto mutate) { if (! e.isValid()) mutate(); };
        if (o.group != ElementGroup::Thirteenth) tryFix ([&] { e.thirteenth = Thirteenth::None; });
        if (o.group != ElementGroup::Eleventh)   tryFix ([&] { e.eleventh = Eleventh::None; });
        if (o.group != ElementGroup::Ninth)      tryFix ([&] { e.ninth = Ninth::None; });
        if (o.group != ElementGroup::Seventh)    tryFix ([&] { e.seventh = Seventh::Flat7; });
        if (o.group != ElementGroup::Seventh)    tryFix ([&] { e.seventh = Seventh::None; });
        if (o.group != ElementGroup::Base)       tryFix ([&] { e.triad = Triad::Major; });
        tryFix ([&] { e.thirteenth = Thirteenth::None; e.eleventh = Eleventh::None; e.ninth = Ninth::None; });
        tryFix ([&] { e = Elements {}; });

        Elements withBass = e;
        withBass.bassInterval = std::max (0, bassFor (bassRole, e));
        return withBass;
    }
}
