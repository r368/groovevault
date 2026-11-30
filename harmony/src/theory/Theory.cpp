#include "Theory.h"
#include <cctype>
#include <algorithm>
#include <cmath>
#include <map>

namespace hm
{
    // ================================================================== names
    namespace
    {
        const char* sharpNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const char* flatNames[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    }

    std::string pcName (int pc, bool flats)
    {
        return (flats ? flatNames : sharpNames)[wrapPc (pc)];
    }

    std::string noteName (int midiNote, bool flats)
    {
        return pcName (midiNote, flats) + std::to_string (midiNote / 12 - 2);
    }

    bool keyPrefersFlats (int rootPc, bool minorish)
    {
        rootPc = wrapPc (rootPc);
        if (minorish)
            return rootPc == 2 || rootPc == 7 || rootPc == 0 || rootPc == 5 || rootPc == 10 || rootPc == 3;
        return rootPc == 5 || rootPc == 10 || rootPc == 3 || rootPc == 8 || rootPc == 1;
    }

    int parsePc (const std::string& name)
    {
        if (name.empty()) return -1;
        static const std::map<char, int> base { { 'C', 0 }, { 'D', 2 }, { 'E', 4 }, { 'F', 5 }, { 'G', 7 }, { 'A', 9 }, { 'B', 11 } };
        auto it = base.find ((char) std::toupper ((unsigned char) name[0]));
        if (it == base.end()) return -1;
        int pc = it->second;
        for (size_t i = 1; i < name.size(); ++i)
        {
            if (name[i] == '#') ++pc;
            else if (name[i] == 'b') --pc;
            else return -1;
        }
        return wrapPc (pc);
    }

    std::string degreeLabel (int semis, const Elements& e)
    {
        switch (wrapPc (semis))
        {
            case 0:  return "R";
            case 1:  return "b9";
            case 2:  return e.triad == Triad::Sus2 ? "2" : "9";
            case 3:  return e.hasMinorThird() ? "b3" : "#9";
            case 4:  return "3";
            case 5:  return e.triad == Triad::Sus4 ? "4" : "11";
            case 6:  return e.triad == Triad::Dim ? "b5" : "#11";
            case 7:  return "5";
            case 8:  return e.triad == Triad::Aug ? "#5" : "b13";
            case 9:  return e.seventh == Seventh::Dim7 ? "bb7" : (e.seventh == Seventh::Sixth ? "6" : "13");
            case 10: return "b7";
            default: return "7";
        }
    }

    // =============================================================== elements
    std::vector<int> Elements::intervals() const
    {
        std::vector<int> v { 0 };
        switch (triad)
        {
            case Triad::Major: v.push_back (4); if (! omit5) v.push_back (7); break;
            case Triad::Minor: v.push_back (3); if (! omit5) v.push_back (7); break;
            case Triad::Dim:   v.push_back (3); v.push_back (6); break;
            case Triad::Aug:   v.push_back (4); v.push_back (8); break;
            case Triad::Sus2:  v.push_back (2); if (! omit5) v.push_back (7); break;
            case Triad::Sus4:  v.push_back (5); if (! omit5) v.push_back (7); break;
            case Triad::Power: v.push_back (7); break;
        }
        switch (seventh)
        {
            case Seventh::None:  break;
            case Seventh::Sixth: v.push_back (9); break;
            case Seventh::Flat7: v.push_back (10); break;
            case Seventh::Maj7:  v.push_back (11); break;
            case Seventh::Dim7:  v.push_back (9); break;
        }
        if (ninth == Ninth::Nat)   v.push_back (14);
        if (ninth == Ninth::Flat)  v.push_back (13);
        if (ninth == Ninth::Sharp) v.push_back (15);
        if (eleventh == Eleventh::Nat)   v.push_back (17);
        if (eleventh == Eleventh::Sharp) v.push_back (18);
        if (thirteenth == Thirteenth::Nat)  v.push_back (21);
        if (thirteenth == Thirteenth::Flat) v.push_back (20);
        std::sort (v.begin(), v.end());
        return v;
    }

    PcMask Elements::mask (int rootPc) const
    {
        PcMask m = 0;
        for (int i : intervals())
            m |= (PcMask) (1u << wrapPc (rootPc + i));
        return m;
    }

    int Elements::complexity() const
    {
        int c = 0;
        switch (triad)
        {
            case Triad::Major: case Triad::Minor: break;
            case Triad::Power: c += 2; break;
            case Triad::Sus2: case Triad::Sus4: c += 4; break;
            case Triad::Dim: c += 5; break;
            case Triad::Aug: c += 6; break;
        }
        switch (seventh)
        {
            case Seventh::None: break;
            case Seventh::Flat7: case Seventh::Maj7: c += 4; break;
            case Seventh::Sixth: c += 5; break;
            case Seventh::Dim7: c += 3; break;
        }
        const bool hasSev = seventh == Seventh::Flat7 || seventh == Seventh::Maj7;
        if (ninth == Ninth::Nat) c += hasSev ? 4 : 5;
        if (ninth == Ninth::Flat || ninth == Ninth::Sharp) c += 8;
        if (eleventh == Eleventh::Nat) c += 6;
        if (eleventh == Eleventh::Sharp) c += 8;
        if (thirteenth == Thirteenth::Nat) c += 6;
        if (thirteenth == Thirteenth::Flat) c += 12;
        if (omit5) c += 1;
        if (bassInterval != 0) c += 3;
        return c;
    }

    bool Elements::isValid() const
    {
        const bool hasSev = seventh == Seventh::Flat7 || seventh == Seventh::Maj7;
        const bool perfectFifth = triad == Triad::Major || triad == Triad::Minor || triad == Triad::Sus2 || triad == Triad::Sus4;

        if (omit5 && ! perfectFifth) return false;
        if (bassInterval < 0 || bassInterval > 11) return false;

        if (triad == Triad::Power)
            return seventh == Seventh::None && ninth == Ninth::None && eleventh == Eleventh::None && thirteenth == Thirteenth::None && ! omit5;

        if (seventh == Seventh::Dim7)
            return triad == Triad::Dim && ninth == Ninth::None && eleventh == Eleventh::None && thirteenth == Thirteenth::None;

        if (seventh == Seventh::Sixth && ! (triad == Triad::Major || triad == Triad::Minor)) return false;
        if (seventh == Seventh::Maj7 && triad == Triad::Dim) return false;
        if (seventh == Seventh::Sixth && thirteenth != Thirteenth::None) return false;

        if (triad == Triad::Sus2 && ninth == Ninth::Nat) return false;
        if (triad == Triad::Sus4 && eleventh == Eleventh::Nat) return false;
        if (triad == Triad::Minor && ninth == Ninth::Sharp) return false;
        if (triad == Triad::Dim && (eleventh == Eleventh::Sharp || ninth == Ninth::Sharp)) return false;
        if (triad == Triad::Aug && (thirteenth == Thirteenth::Flat || seventh == Seventh::Sixth)) return false;
        if (triad != Triad::Major && triad != Triad::Aug && ninth == Ninth::Sharp) return false;
        if ((triad == Triad::Sus2 || triad == Triad::Sus4) && eleventh == Eleventh::Sharp) return false;
        if (triad == Triad::Sus4 && ninth != Ninth::None && ninth != Ninth::Nat) return false;

        if (! hasSev)
        {
            // Without a 7th only the gentle "add" colours make sense.
            if (ninth == Ninth::Flat || ninth == Ninth::Sharp) return false;
            if (thirteenth != Thirteenth::None) return false;
            if (seventh == Seventh::Sixth && eleventh != Eleventh::None) return false;
            if ((triad == Triad::Dim || triad == Triad::Aug) && (ninth != Ninth::None || eleventh != Eleventh::None)) return false;
            if (eleventh == Eleventh::Sharp && triad != Triad::Major) return false;
            if (ninth != Ninth::None && eleventh != Eleventh::None) return false;
        }
        else
        {
            if (triad == Triad::Dim && (thirteenth != Thirteenth::None || ninth == Ninth::Flat)) return false;
            // An 11 sitting on a major 3rd clashes; players use #11 there.
            if (eleventh == Eleventh::Nat && (triad == Triad::Major || triad == Triad::Aug)) return false;
            if (triad == Triad::Aug && seventh == Seventh::Maj7 && ninth != Ninth::None && ninth != Ninth::Nat) return false;
        }
        return true;
    }

    std::string Elements::suffix() const
    {
        if (triad == Triad::Power) return "5";

        std::vector<std::string> tail;   // leftovers shown in brackets
        const bool hasSev = seventh == Seventh::Flat7 || seventh == Seventh::Maj7;
        std::string core;

        bool used9 = false, used11 = false, used13 = false;

        if (seventh == Seventh::Dim7)
            core = "dim7";
        else if (seventh == Seventh::Sixth)
        {
            core = std::string (triad == Triad::Minor ? "m" : "") + (ninth == Ninth::Nat ? "6/9" : "6");
            used9 = ninth == Ninth::Nat;
        }
        else if (hasSev)
        {
            int ext = 7;
            if (ninth == Ninth::Nat) { ext = 9; used9 = true; }
            if (ninth == Ninth::Nat && eleventh == Eleventh::Nat) { ext = 11; used11 = true; }
            if (ninth == Ninth::Nat && thirteenth == Thirteenth::Nat)
            {
                ext = 13; used13 = true;
                used11 = false;   // "m13" means no 11; with it the name says "m13(11)"
            }
            const auto n = std::to_string (ext);
            const bool maj = seventh == Seventh::Maj7;
            switch (triad)
            {
                case Triad::Major: core = maj ? "maj" + n : n; break;
                case Triad::Minor: core = maj ? "m(maj" + n + ")" : "m" + n; break;
                case Triad::Dim:   core = "m" + n + "b5"; break;
                case Triad::Aug:   core = maj ? "maj" + n + "#5" : n + "#5"; break;
                case Triad::Sus2:  core = (maj ? "maj" + n : n) + "sus2"; break;
                case Triad::Sus4:  core = (maj ? "maj" + n : n) + "sus4"; break;
                case Triad::Power: break;
            }
        }
        else
        {
            switch (triad)
            {
                case Triad::Major: core = ""; break;
                case Triad::Minor: core = "m"; break;
                case Triad::Dim:   core = "dim"; break;
                case Triad::Aug:   core = "aug"; break;
                case Triad::Sus2:  core = "sus2"; break;
                case Triad::Sus4:  core = "sus4"; break;
                case Triad::Power: break;
            }
        }

        const std::string add = hasSev || seventh == Seventh::Sixth || seventh == Seventh::Dim7 ? "" : "add";
        if (! used9)
        {
            if (ninth == Ninth::Nat)   tail.push_back (add + "9");
            if (ninth == Ninth::Flat)  tail.push_back ("b9");
            if (ninth == Ninth::Sharp) tail.push_back ("#9");
        }
        if (! used11)
        {
            if (eleventh == Eleventh::Nat)   tail.push_back (add + "11");
            if (eleventh == Eleventh::Sharp) tail.push_back (add.empty() ? "#11" : "add#11");
        }
        if (! used13)
        {
            if (thirteenth == Thirteenth::Nat)  tail.push_back ("13");
            if (thirteenth == Thirteenth::Flat) tail.push_back ("b13");
        }

        if (tail.empty())
            return core;

        std::string t;
        for (size_t i = 0; i < tail.size(); ++i)
            t += (i ? "," : "") + tail[i];

        // "Cadd9" reads better than "C(add9)"; everything else gets brackets.
        if (core.empty() && tail.size() == 1)
            return t;
        return core + "(" + t + ")";
    }

    // ================================================================== chord
    std::string Chord::name (bool flats) const
    {
        if (! valid) return "N.C.";
        auto s = pcName (rootPc, flats) + el.suffix();
        if (el.bassInterval != 0)
            s += "/" + pcName (bassPc(), flats);
        return s;
    }

    std::vector<int> Chord::pcs() const
    {
        std::vector<int> v;
        for (int i : el.intervals())
        {
            const int pc = wrapPc (rootPc + i);
            if (std::find (v.begin(), v.end(), pc) == v.end())
                v.push_back (pc);
        }
        return v;
    }

    // ============================================================== detection
    namespace
    {
        struct Template { Elements el; PcMask mask0; int complexity; };

        const std::vector<Template>& templates()
        {
            static const std::vector<Template> list = []
            {
                std::vector<Template> all;
                std::map<PcMask, size_t> byMask;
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
                        const auto m = el.mask (0);
                        const int cx = el.complexity();
                        auto it = byMask.find (m);
                        if (it == byMask.end())
                        {
                            byMask[m] = all.size();
                            all.push_back ({ el, m, cx });
                        }
                        else if (cx < all[it->second].complexity)
                            all[it->second] = { el, m, cx };
                    }
                return all;
            }();
            return list;
        }

        PcMask rotate (PcMask m, int r)
        {
            PcMask out = 0;
            for (int i = 0; i < 12; ++i)
                if (m & (1u << i)) out |= (PcMask) (1u << wrapPc (i + r));
            return out;
        }

        bool hasPerfectFifth (const Elements& e)
        {
            return e.triad == Triad::Major || e.triad == Triad::Minor || e.triad == Triad::Sus2
                || e.triad == Triad::Sus4 || e.triad == Triad::Power;
        }
    }

    Detection detectChord (const std::bitset<128>& notes)
    {
        std::vector<int> v;
        for (int i = 0; i < 128; ++i)
            if (notes[(size_t) i]) v.push_back (i);
        return detectChord (v);
    }

    Detection detectChord (const std::vector<int>& notes)
    {
        Detection d;
        for (int n : notes)
        {
            if (n < 0 || n > 127) continue;
            d.heard |= (PcMask) (1u << (n % 12));
            if (d.lowestNote < 0 || n < d.lowestNote) d.lowestNote = n;
        }
        if (d.heard == 0)
            return d;

        const int bass = d.lowestNote % 12;

        if (popcount (d.heard) == 1)
        {
            d.singleNote = true;
            d.chord.valid = true;
            d.chord.rootPc = bass;
            d.chord.el = {};
            return d;
        }

        struct Cand { Chord c; int score; PcMask extras; bool exact; };
        std::vector<Cand> cands;

        for (int r = 0; r < 12; ++r)
        {
            if (! (d.heard & (1u << r))) continue;   // the root has to be sounding

            for (const auto& t : templates())
            {
                const PcMask T = rotate (t.mask0, r);
                PcMask required = T;
                if (hasPerfectFifth (t.el) && t.el.triad != Triad::Power)
                    required &= (PcMask) ~(1u << wrapPc (r + 7));   // the 5th is optional

                const int missing = popcount ((PcMask) (required & ~d.heard));
                // A bass note outside the chord is a slash chord, scored below, not an "extra".
                const int extra   = popcount ((PcMask) (d.heard & ~T & ~(1u << bass)));
                const int matched = popcount ((PcMask) (d.heard & T));
                if (missing > 1) continue;

                int score = 100 - 18 * missing - 18 * extra - t.complexity + 3 * matched;
                if (bass == r) score += 12;
                else if (! (T & (1u << bass))) score -= 8;
                // An unplayed 5th is normal in root position, suspicious in an inversion.
                if ((required != T) && ! (d.heard & (1u << wrapPc (r + 7))))
                    score -= bass == r ? 2 : 10;

                Chord c;
                c.valid = true;
                c.rootPc = r;
                c.el = t.el;
                c.el.bassInterval = wrapPc (bass - r);
                cands.push_back ({ c, score, (PcMask) (d.heard & ~T), missing == 0 && extra == 0 });
            }
        }

        if (cands.empty())
        {
            d.chord.valid = true;
            d.chord.rootPc = bass;
            d.chord.el.triad = Triad::Power;
            d.extras = (PcMask) (d.heard & ~d.chord.mask());
            return d;
        }

        std::stable_sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.score > b.score; });
        d.chord = cands.front().c;
        d.extras = (PcMask) (cands.front().extras & ~(1u << bass));

        // Alternatives: other names for exactly the same notes (nothing missing, nothing left over).
        for (size_t i = 1; i < cands.size() && d.alternatives.size() < 4; ++i)
        {
            if (cands[i].score < cands.front().score - 30) break;
            if (! cands[i].exact) continue;
            bool dup = false;
            for (const auto& a : d.alternatives) dup |= a == cands[i].c;
            if (! dup && ! (cands[i].c == d.chord)) d.alternatives.push_back (cands[i].c);
        }
        return d;
    }

    // ================================================================= scales
    const std::vector<ScaleDef>& scaleLibrary()
    {
        static const std::vector<ScaleDef> lib {
            { "Major (Ionian)",        { 0, 2, 4, 5, 7, 9, 11 },     "bright, happy, settled", 1 },
            { "Natural Minor (Aeolian)", { 0, 2, 3, 5, 7, 8, 10 },   "sad, serious, emotional", 1 },
            { "Mixolydian",            { 0, 2, 4, 5, 7, 9, 10 },     "bluesy, rock, gospel - the home of 7 chords", 2 },
            { "Dorian",                { 0, 2, 3, 5, 7, 9, 10 },     "minor but soulful - funk, R&B, neo-soul", 2 },
            { "Major Pentatonic",      { 0, 2, 4, 7, 9 },            "open and safe - pop, country, gospel runs", 2 },
            { "Minor Pentatonic",      { 0, 3, 5, 7, 10 },           "rock, blues, hip-hop riffs", 2 },
            { "Lydian",                { 0, 2, 4, 6, 7, 9, 11 },     "dreamy, floating, film score", 3 },
            { "Phrygian",              { 0, 1, 3, 5, 7, 8, 10 },     "dark, Spanish, metal, trap", 3 },
            { "Harmonic Minor",        { 0, 2, 3, 5, 7, 8, 11 },     "dramatic, classical, exotic", 3 },
            { "Blues",                 { 0, 3, 5, 6, 7, 10 },        "the blues 'blue note' sound", 3 },
            { "Melodic Minor",         { 0, 2, 3, 5, 7, 9, 11 },     "smooth, jazzy minor", 4 },
            { "Phrygian Dominant",     { 0, 1, 4, 5, 7, 8, 10 },     "Middle-Eastern, flamenco, drill", 4 },
            { "Lydian Dominant",       { 0, 2, 4, 6, 7, 9, 10 },     "bright and bluesy - funk and jazz", 4 },
            { "Major Blues",           { 0, 2, 3, 4, 7, 9 },         "country and gospel licks", 4 },
            { "Locrian",               { 0, 1, 3, 5, 6, 8, 10 },     "unstable, tense", 5 },
            { "Locrian #2",            { 0, 2, 3, 5, 6, 8, 10 },     "smooth home for m7b5 chords", 5 },
            { "Whole Tone",            { 0, 2, 4, 6, 8, 10 },        "dream sequence, floating", 5 },
            { "Diminished (Whole-Half)", { 0, 2, 3, 5, 6, 8, 9, 11 }, "symmetrical, horror, tension", 5 },
            { "Altered",               { 0, 1, 3, 4, 6, 8, 10 },     "maximum tension that wants to resolve", 6 },
            { "Diminished (Half-Whole)", { 0, 1, 3, 4, 6, 7, 9, 10 }, "tense jazz dominant colour", 6 },
            { "Lydian Augmented",      { 0, 2, 4, 6, 8, 9, 11 },     "bright, unresolved, cinematic", 6 },
        };
        return lib;
    }

    std::vector<int> ScaleMatch::pcs() const
    {
        std::vector<int> v;
        if (scale != nullptr)
            for (int s : scale->steps) v.push_back (wrapPc (rootPc + s));
        return v;
    }

    std::string ScaleMatch::label (bool flats) const
    {
        return pcName (rootPc, flats) + " " + (scale != nullptr ? scale->name : "");
    }

    std::vector<ScaleMatch> scalesForChord (const Chord& c)
    {
        std::vector<ScaleMatch> out;
        if (! c.valid) return out;

        const PcMask chord = c.mask();
        // The core: root, 3rd (or sus note) and 5th. Pentatonics often skip the 7th and still sound right.
        Elements core = c.el;
        core.seventh = c.el.seventh == Seventh::Dim7 ? Seventh::Dim7 : Seventh::None;
        core.ninth = Ninth::None; core.eleventh = Eleventh::None; core.thirteenth = Thirteenth::None;
        const PcMask coreMask = core.mask (c.rootPc);

        for (const auto& s : scaleLibrary())
        {
            PcMask sm = 0;
            for (int st : s.steps) sm |= (PcMask) (1u << wrapPc (c.rootPc + st));
            const bool all = (chord & ~sm) == 0;
            const bool coreFits = (coreMask & ~sm) == 0;
            if (all || (coreFits && s.steps.size() < 7))
                out.push_back ({ &s, c.rootPc, all });
        }
        std::stable_sort (out.begin(), out.end(), [] (const ScaleMatch& a, const ScaleMatch& b)
        {
            if (a.fitsEveryNote != b.fitsEveryNote) return a.fitsEveryNote;
            return a.scale->commonness < b.scale->commonness;
        });
        return out;
    }

    std::vector<KeyHome> keysContaining (const Chord& c)
    {
        std::vector<KeyHome> out;
        if (! c.valid) return out;
        static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int harm[7]  = { 0, 2, 3, 5, 7, 8, 11 };
        static const char* romans[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };

        Elements e = c.el; e.bassInterval = 0;
        const PcMask cm = e.mask (c.rootPc);

        auto numeral = [&] (int degree)
        {
            std::string r = romans[degree];
            const bool lower = c.el.triad == Triad::Minor || c.el.triad == Triad::Dim;
            if (lower) std::transform (r.begin(), r.end(), r.begin(), [] (char ch) { return (char) std::tolower (ch); });
            if (c.el.triad == Triad::Dim) r += c.el.seventh == Seventh::Flat7 ? "ø" : "°";
            if (c.el.triad == Triad::Aug) r += "+";
            if (c.el.seventh == Seventh::Flat7 && c.el.triad != Triad::Dim) r += "7";
            if (c.el.seventh == Seventh::Maj7) r += "maj7";
            if (c.el.seventh == Seventh::Dim7) r += "7";
            return r;
        };

        auto scan = [&] (const int* steps, bool minorKey)
        {
            for (int k = 0; k < 12; ++k)
            {
                PcMask sm = 0;
                for (int i = 0; i < 7; ++i) sm |= (PcMask) (1u << wrapPc (k + steps[i]));
                if ((cm & ~sm) != 0) continue;
                for (int i = 0; i < 7; ++i)
                    if (wrapPc (k + steps[i]) == c.rootPc)
                        out.push_back ({ k, minorKey, numeral (i) });
            }
        };
        scan (major, false);
        if (out.empty())
            scan (harm, true);

        // The chord's own key first.
        std::stable_sort (out.begin(), out.end(), [&] (const KeyHome& a, const KeyHome& b)
        {
            return (a.keyPc == c.rootPc) > (b.keyPc == c.rootPc);
        });
        return out;
    }

    KeyGuess guessKey (const std::array<double, 12>& w)
    {
        static const double majP[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double minP[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

        double total = 0.0;
        for (double x : w) total += x;
        KeyGuess best;
        if (total <= 0.0) return best;

        auto corr = [&] (const double* prof, int key)
        {
            double mx = 0, my = 0;
            for (int i = 0; i < 12; ++i) { mx += w[(size_t) wrapPc (i + key)]; my += prof[i]; }
            mx /= 12; my /= 12;
            double num = 0, dx = 0, dy = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double a = w[(size_t) wrapPc (i + key)] - mx, b = prof[i] - my;
                num += a * b; dx += a * a; dy += b * b;
            }
            return dx > 0 && dy > 0 ? num / std::sqrt (dx * dy) : 0.0;
        };

        double bestR = -2.0;
        for (int k = 0; k < 12; ++k)
            for (int m = 0; m < 2; ++m)
            {
                const double r = corr (m ? minP : majP, k);
                if (r > bestR) { bestR = r; best.keyPc = k; best.minor = m == 1; }
            }
        best.confidence = std::max (0.0, bestR);
        best.valid = true;
        return best;
    }
}
