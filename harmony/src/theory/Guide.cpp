#include "Guide.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace hm
{
    // ================================================================== keys
    std::string Key::name (bool) const
    {
        return pcName (tonicPc, keyPrefersFlats (tonicPc, minor)) + (minor ? " minor" : " major");
    }

    PcMask Key::scaleMask() const
    {
        static const int maj[7] = { 0, 2, 4, 5, 7, 9, 11 }, min[7] = { 0, 2, 3, 5, 7, 8, 10 };
        PcMask m = 0;
        for (int i = 0; i < 7; ++i) m |= (PcMask) (1u << wrapPc (tonicPc + (minor ? min[i] : maj[i])));
        return m;
    }

    Key keyFromGuess (const KeyGuess& g, const Chord& fallback)
    {
        Key k;
        if (g.valid && g.confidence > 0.3) { k.tonicPc = g.keyPc; k.minor = g.minor; return k; }
        if (fallback.valid) { k.tonicPc = fallback.rootPc; k.minor = fallback.el.hasMinorThird(); }
        return k;
    }

    const char* functionName (Function f)
    {
        switch (f)
        {
            case Function::Tonic:       return "rest";
            case Function::Predominant: return "moving";
            case Function::Dominant:    return "pull home";
            case Function::Colour:      return "colour";
        }
        return "";
    }

    const char* directionName (Direction d)
    {
        switch (d)
        {
            case Direction::Natural:  return "Natural";
            case Direction::Home:     return "Go home";
            case Direction::Tension:  return "Build tension";
            case Direction::Lift:     return "Lift";
            case Direction::Darker:   return "Darker";
            case Direction::Smooth:   return "Smooth";
            case Direction::Surprise: return "Surprise";
            case Direction::Count:    break;
        }
        return "";
    }

    const char* directionHint (Direction d)
    {
        switch (d)
        {
            case Direction::Natural:  return "The moves songs make most often from here";
            case Direction::Home:     return "Release the tension and land on the home chord";
            case Direction::Tension:  return "Pull away from home and make the listener lean in";
            case Direction::Lift:     return "Brighter, more open, more hopeful";
            case Direction::Darker:   return "Moodier and heavier, often borrowed from the minor key";
            case Direction::Smooth:   return "Chords that share the most notes, so parts barely move";
            case Direction::Surprise: return "Colour from outside the key that still connects";
            case Direction::Count:    break;
        }
        return "";
    }

    // ============================================================ analysis
    namespace
    {
        int iv (const Chord& c, const Key& k) { return wrapPc (c.rootPc - k.tonicPc); }

        bool isDominantSeventh (const Chord& c)
        {
            return c.el.triad == Triad::Major && c.el.seventh == Seventh::Flat7;
        }

        bool isDominantish (const Chord& c)
        {
            return c.el.triad == Triad::Major && (c.el.seventh == Seventh::Flat7 || c.el.seventh == Seventh::None);
        }

        // Diatonic chord roots (semitones from the tonic).
        const int majorRoots[7] = { 0, 2, 4, 5, 7, 9, 11 };
        const int minorRoots[7] = { 0, 2, 3, 5, 7, 8, 10 };

        bool inKey (const Chord& c, const Key& k)
        {
            Elements e = c.el; e.bassInterval = 0;
            const PcMask m = e.mask (c.rootPc);
            if ((m & ~k.scaleMask()) == 0) return true;
            if (k.minor)
            {
                // Harmonic minor: raised 7th for V and vii°.
                Key hk = k;
                PcMask hm = (PcMask) ((hk.scaleMask() & ~(1u << wrapPc (k.tonicPc + 10))) | (1u << wrapPc (k.tonicPc + 11)));
                return (m & ~hm) == 0;
            }
            return false;
        }

        std::string numeralText (int interval, const Chord& c)
        {
            static const char* up[12] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
            std::string r = up[wrapPc (interval)];
            const bool lower = c.el.triad == Triad::Minor || c.el.triad == Triad::Dim;
            if (lower)
                for (auto& ch : r) if (ch == 'I' || ch == 'V') ch = (char) std::tolower ((unsigned char) ch);
            switch (c.el.triad)
            {
                case Triad::Dim:   r += c.el.seventh == Seventh::Flat7 ? "\xc3\xb8" "7" : (c.el.seventh == Seventh::Dim7 ? "\xc2\xb0" "7" : "\xc2\xb0"); return r;
                case Triad::Aug:   r += "+"; break;
                case Triad::Sus2:  r += "sus2"; break;
                case Triad::Sus4:  r += "sus4"; break;
                case Triad::Power: r += "5"; break;
                case Triad::Major: case Triad::Minor: break;
            }
            // Show the top natural extension the way players say it: V9, Imaj9, ii11, V13.
            const char* ext = "7";
            if (c.el.thirteenth == Thirteenth::Nat) ext = "13";
            else if (c.el.eleventh == Eleventh::Nat && c.el.triad == Triad::Minor) ext = "11";
            else if (c.el.ninth == Ninth::Nat) ext = "9";
            if (c.el.seventh == Seventh::Flat7) r += ext;
            else if (c.el.seventh == Seventh::Maj7) r += std::string ("maj") + ext;
            else if (c.el.seventh == Seventh::Sixth) r += c.el.ninth == Ninth::Nat ? "6/9" : "6";
            return r;
        }

        // The diatonic chord a secondary dominant points at, or -1.
        int secondaryTarget (const Chord& c, const Key& k)
        {
            if (! isDominantish (c) || inKey (c, k)) return -1;
            if (iv (c, k) == 0 && k.minor && c.el.seventh == Seventh::None) return -1;   // Picardy third, not V/iv
            const int target = wrapPc (iv (c, k) - 7);
            const int* roots = k.minor ? minorRoots : majorRoots;
            for (int i = 1; i < 7; ++i)
                if (roots[i] == target && ! (k.minor ? (target == 2) : (target == 11)))   // no V/ii° or V/vii°
                    return target;
            return -1;
        }

        int fifthsPos (int pc, int tonic)
        {
            int p = wrapPc ((pc - tonic) * 7);   // 0 = tonic, 1 = dominant side ...
            if (p > 6) p -= 12;
            return p;
        }
    }

    KeyGuess guessKeyFromChords (const std::vector<Chord>& chords, const std::array<double, 12>& noteWeights)
    {
        KeyGuess out;
        if (chords.size() < 2) return out;
        const auto profile = guessKey (noteWeights);
        const size_t first = chords.size() > 24 ? chords.size() - 24 : 0;
        double best = -1e9, second = -1e9;
        for (int k = 0; k < 24; ++k)
        {
            const Key key { k % 12, k >= 12 };
            double score = 0.0, totalW = 0.0;
            for (size_t i = first; i < chords.size(); ++i)
            {
                Chord c = chords[i]; c.el.bassInterval = 0;
                if (! c.valid) continue;
                const double w = 0.6 + 0.4 * (double) (i - first + 1) / (double) (chords.size() - first);   // newer counts more
                totalW += w;
                Elements tri = c.el; tri.seventh = Seventh::None; tri.ninth = Ninth::None; tri.eleventh = Eleventh::None; tri.thirteenth = Thirteenth::None;
                Chord core = c; core.el = tri;
                if (inKey (c, key)) score += 1.0 * w;
                else if (inKey (core, key)) score += 0.6 * w;          // the triad fits, a colour note doesn't
                else if (secondaryTarget (c, key) >= 0) score += 0.2 * w;
                else score -= 0.8 * w;

                const int d = iv (c, key);
                const bool tonicQuality = key.minor ? c.el.hasMinorThird() && c.el.triad != Triad::Dim : c.el.triad == Triad::Major;
                if (d == 0 && tonicQuality) score += 0.7 * w;           // home chord
                if (i + 1 < chords.size())
                {
                    Chord n = chords[i + 1]; n.el.bassInterval = 0;
                    // A dominant resolving down a fifth onto the key's tonic: the strongest key signal there is.
                    if (d == 7 && isDominantish (c) && iv (n, key) == 0) score += (c.el.seventh == Seventh::Flat7 ? 1.6 : 1.0) * w;
                    if (d == 5 && iv (n, key) == 0) score += 0.4 * w;   // plagal IV -> I
                }
            }
            if (iv (chords[first], key) == 0) score += 0.4;              // songs often start at home
            if (profile.valid && profile.keyPc == key.tonicPc && profile.minor == key.minor) score += 0.3;
            if (totalW > 0) score /= totalW;
            if (score > best) { second = best; best = score; out.keyPc = key.tonicPc; out.minor = key.minor; }
            else if (score > second) second = score;
        }
        out.valid = true;
        // Confidence: how clearly the winner beats the runner-up, and how many chords we have.
        const double margin = std::clamp ((best - second) / 0.6, 0.0, 1.0);
        const double amount = std::min (1.0, (double) (chords.size() - first) / 6.0);
        out.confidence = std::clamp (0.35 + 0.65 * margin * amount, 0.0, 1.0);
        return out;
    }

    std::string romanNumeral (const Chord& c, const Key& k)
    {
        if (! c.valid) return {};
        const int i = iv (c, k);
        std::string r = numeralText (i, c);
        if (inKey (c, k))
        {
            // Inside the key the plain degree names read better: "ii" not "II" etc. are already right.
            // Degrees are counted from the key's own scale, so the minor key's III, VI, VII carry no flat.
            if (r.size() > 1 && (r[0] == 'b' || r[0] == '#')) r.erase (0, 1);
            return r;
        }
        if (const int t = secondaryTarget (c, k); t >= 0)
        {
            Chord target; target.valid = true; target.rootPc = wrapPc (k.tonicPc + t);
            const int* roots = k.minor ? minorRoots : majorRoots;
            // Quality of the target in the key, for the numeral's case.
            static const Triad majQ[7] = { Triad::Major, Triad::Minor, Triad::Minor, Triad::Major, Triad::Major, Triad::Minor, Triad::Dim };
            static const Triad minQ[7] = { Triad::Minor, Triad::Dim, Triad::Major, Triad::Minor, Triad::Major, Triad::Major, Triad::Major };
            for (int d = 0; d < 7; ++d) if (roots[d] == t) target.el.triad = (k.minor ? minQ : majQ)[d];
            return std::string (c.el.seventh == Seventh::Flat7 ? "V7/" : "V/") + numeralText (t, target);
        }
        return r;
    }

    Function functionOf (const Chord& c, const Key& k)
    {
        if (! c.valid) return Function::Tonic;
        const int i = iv (c, k);
        if (secondaryTarget (c, k) >= 0) return Function::Colour;
        if (i == 1 && isDominantSeventh (c)) return Function::Dominant;          // tritone sub
        if (c.el.seventh == Seventh::Dim7) return Function::Dominant;
        if (! k.minor)
        {
            switch (i)
            {
                case 0: case 4: case 9: case 3: return Function::Tonic;
                case 2: case 5: case 8: case 1: return Function::Predominant;
                case 7: case 11: return Function::Dominant;
                case 10: return Function::Predominant;
                default: return Function::Colour;
            }
        }
        switch (i)
        {
            case 0: case 3: return Function::Tonic;
            case 2: case 5: case 8: case 1: return Function::Predominant;
            case 7: case 11: case 10: return Function::Dominant;
            default: return Function::Colour;
        }
    }

    double tensionOf (const Chord& c, const Key& k)
    {
        if (! c.valid) return 0.0;
        double t = 0.0;
        switch (functionOf (c, k))
        {
            case Function::Tonic:       t = iv (c, k) == 0 ? 0.0 : 0.15; break;
            case Function::Predominant: t = 0.4; break;
            case Function::Dominant:    t = 0.68; break;
            case Function::Colour:      t = 0.6; break;
        }
        Elements e = c.el; e.bassInterval = 0;
        const PcMask m = e.mask (c.rootPc);
        t += 0.1 * std::min (3, popcount ((PcMask) (m & ~k.scaleMask())));
        for (int a = 0; a < 12; ++a)
            if ((m & (1u << a)) && (m & (1u << wrapPc (a + 6)))) { t += 0.12; break; }   // a tritone
        if (c.el.ninth == Ninth::Flat || c.el.ninth == Ninth::Sharp) t += 0.15;
        if (c.el.thirteenth == Thirteenth::Flat) t += 0.08;
        if (c.el.triad == Triad::Sus4) t += 0.06;
        if (c.el.triad == Triad::Aug || c.el.triad == Triad::Dim) t += 0.1;
        if (c.el.bassInterval != 0) t += 0.05;
        return std::clamp (t, 0.0, 1.0);
    }

    double brightnessOf (const Chord& c, const Key& k)
    {
        if (! c.valid) return 0.0;
        double sum = 0.0;
        const auto pcs = c.pcs();
        for (int pc : pcs) sum += fifthsPos (pc, k.tonicPc);
        double b = sum / (double) pcs.size();
        const double home = k.minor ? (0 - 3 + 1) / 3.0 : (0 + 4 + 1) / 3.0;   // tonic triad average
        b -= home;
        if (c.el.triad == Triad::Major) b += 0.6;
        if (c.el.triad == Triad::Minor || c.el.triad == Triad::Dim) b -= 0.6;
        return b / 3.0;
    }

    int sharedNotes (const Chord& a, const Chord& b)
    {
        return popcount ((PcMask) (a.mask() & b.mask()));
    }

    int voiceMotion (const Chord& from, const Chord& to)
    {
        const auto f = from.pcs(), t = to.pcs();
        if (f.empty() || t.empty()) return 0;
        int total = 0;
        for (int p : t)
        {
            int best = 12;
            for (int q : f) best = std::min (best, std::min (wrapPc (p - q), wrapPc (q - p)));
            total += best;
        }
        return total;
    }

    // ========================================================== suggestions
    namespace
    {
        // How often popular songs move between in-key degrees (rough shares, rows sum to ~1).
        double popPrior (int fromIv, int toIv, bool minor)
        {
            static const std::map<int, std::map<int, double>> maj {
                { 0,  { { 5, .27 }, { 7, .24 }, { 9, .2 }, { 2, .1 }, { 4, .06 }, { 11, .02 } } },
                { 2,  { { 7, .5 }, { 5, .1 }, { 0, .1 }, { 9, .1 }, { 4, .08 }, { 11, .05 } } },
                { 4,  { { 9, .35 }, { 5, .3 }, { 2, .1 }, { 7, .1 }, { 0, .08 } } },
                { 5,  { { 0, .3 }, { 7, .3 }, { 9, .12 }, { 2, .1 }, { 4, .06 } } },
                { 7,  { { 0, .45 }, { 9, .25 }, { 5, .15 }, { 2, .05 }, { 4, .05 } } },
                { 9,  { { 5, .4 }, { 7, .2 }, { 2, .15 }, { 4, .1 }, { 0, .1 } } },
                { 11, { { 0, .6 }, { 4, .2 }, { 9, .1 } } },
            };
            static const std::map<int, std::map<int, double>> min {
                { 0,  { { 5, .25 }, { 8, .25 }, { 10, .2 }, { 7, .15 }, { 3, .1 } } },
                { 2,  { { 7, .5 }, { 0, .2 }, { 8, .1 } } },
                { 3,  { { 8, .3 }, { 5, .25 }, { 10, .2 }, { 0, .1 } } },
                { 5,  { { 0, .3 }, { 7, .25 }, { 10, .2 }, { 8, .1 } } },
                { 7,  { { 0, .6 }, { 8, .2 }, { 5, .05 } } },
                { 8,  { { 10, .35 }, { 0, .2 }, { 5, .15 }, { 3, .15 }, { 7, .1 } } },
                { 10, { { 0, .35 }, { 3, .3 }, { 8, .15 }, { 5, .1 } } },
                { 11, { { 0, .7 } } },
            };
            const auto& tbl = minor ? min : maj;
            auto r = tbl.find (fromIv);
            if (r == tbl.end()) return 0.0;
            auto c = r->second.find (toIv);
            return c == r->second.end() ? 0.0 : c->second;
        }

        double flowScore (Function from, Function to)
        {
            switch (from)
            {
                case Function::Tonic:       return to == Function::Predominant ? 1.0 : to == Function::Dominant ? 0.7 : to == Function::Colour ? 0.6 : 0.4;
                case Function::Predominant: return to == Function::Dominant ? 1.0 : to == Function::Tonic ? 0.6 : to == Function::Colour ? 0.6 : 0.5;
                case Function::Dominant:    return to == Function::Tonic ? 1.0 : to == Function::Predominant ? 0.3 : 0.4;
                case Function::Colour:      return 0.6;
            }
            return 0.5;
        }

        Chord make (int root, Triad t, Seventh s = Seventh::None)
        {
            Chord c; c.valid = true; c.rootPc = wrapPc (root); c.el.triad = t; c.el.seventh = s;
            return c;
        }

        struct Cand { Chord c; std::string kind, note; };

        const char* borrowedColour (int i, bool minorKey)
        {
            if (! minorKey)
                switch (i)
                {
                    case 5:  return "Borrowed from the minor key: bittersweet and emotional";
                    case 8:  return "Borrowed from the minor key: a big, cinematic lift";
                    case 10: return "Borrowed from the minor key: the rock and gospel lift";
                    case 3:  return "Borrowed from the minor key: bold and bright";
                    case 7:  return "Borrowed from the minor key: a softer, modal pull";
                    case 2:  return "Borrowed from the minor key: a darker approach to V";
                    default: break;
                }
            else
                switch (i)
                {
                    case 5:  return "Borrowed from Dorian: a ray of light in minor";
                    case 0:  return "Picardy third: a surprise happy landing";
                    case 1:  return "Neapolitan: dramatic, classical tension";
                    default: break;
                }
            return "Borrowed from the parallel key";
        }
    }

    std::vector<Suggestion> suggestNext (const Chord& current, const Key& key, const GuideOptions& opt, const std::vector<Chord>& recent)
    {
        std::vector<Suggestion> out;
        if (! current.valid) return out;

        const bool sev = opt.sevenths;
        std::vector<Cand> cands;

        // 1. The key's own chords.
        static const Triad majQ[7] = { Triad::Major, Triad::Minor, Triad::Minor, Triad::Major, Triad::Major, Triad::Minor, Triad::Dim };
        static const Seventh majS[7] = { Seventh::Maj7, Seventh::Flat7, Seventh::Flat7, Seventh::Maj7, Seventh::Flat7, Seventh::Flat7, Seventh::Flat7 };
        static const Triad minQ[7] = { Triad::Minor, Triad::Dim, Triad::Major, Triad::Minor, Triad::Major, Triad::Major, Triad::Major };
        static const Seventh minS[7] = { Seventh::Flat7, Seventh::Flat7, Seventh::Maj7, Seventh::Flat7, Seventh::Flat7, Seventh::Maj7, Seventh::Flat7 };
        for (int d = 0; d < 7; ++d)
        {
            const int r = key.tonicPc + (key.minor ? minorRoots : majorRoots)[d];
            const Triad q = (key.minor ? minQ : majQ)[d];
            // V in minor is major (harmonic minor); in-key 7th chords only when asked, but V always gets its 7th.
            const bool isV = d == 4;
            const Seventh s = sev || isV ? (key.minor ? minS : majS)[d] : Seventh::None;
            cands.push_back ({ make (r, q, s), "In key", {} });
        }

        if (opt.allowColour)
        {
            const int t = key.tonicPc;
            // 2. Borrowed chords (modal interchange).
            if (! key.minor)
            {
                cands.push_back ({ make (t + 5, Triad::Minor), "Borrowed", borrowedColour (5, false) });
                cands.push_back ({ make (t + 8, Triad::Major, sev ? Seventh::Maj7 : Seventh::None), "Borrowed", borrowedColour (8, false) });
                cands.push_back ({ make (t + 10, Triad::Major), "Borrowed", borrowedColour (10, false) });
                cands.push_back ({ make (t + 3, Triad::Major), "Borrowed", borrowedColour (3, false) });
                cands.push_back ({ make (t + 7, Triad::Minor, sev ? Seventh::Flat7 : Seventh::None), "Borrowed", borrowedColour (7, false) });
                cands.push_back ({ make (t + 2, Triad::Dim, Seventh::Flat7), "Borrowed", borrowedColour (2, false) });
            }
            else
            {
                cands.push_back ({ make (t + 5, Triad::Major), "Borrowed", borrowedColour (5, true) });
                cands.push_back ({ make (t + 0, Triad::Major), "Borrowed", borrowedColour (0, true) });
                cands.push_back ({ make (t + 1, Triad::Major), "Borrowed", borrowedColour (1, true) });
            }

            // 3. Secondary dominants: V7 of each in-key chord except the tonic and the diminished one.
            const int* roots = key.minor ? minorRoots : majorRoots;
            for (int d = 1; d < 7; ++d)
            {
                const int target = roots[d];
                if ((key.minor && target == 2) || (! key.minor && target == 11)) continue;
                cands.push_back ({ make (t + target + 7, Triad::Major, Seventh::Flat7), "Secondary dominant", {} });
            }

            // 4. Tritone substitute for V7.
            cands.push_back ({ make (t + 1, Triad::Major, Seventh::Flat7), "Tritone sub", "Tritone sub for V7: slides down a half step into the home chord" });

            // 5. Chromatic mediants of the current chord (same quality, root a 3rd away).
            if (current.el.triad == Triad::Major || current.el.triad == Triad::Minor)
                for (int m : { 3, 4, 8, 9 })
                    cands.push_back ({ make (current.rootPc + m, current.el.triad), "Chromatic mediant",
                                       "Chromatic mediant: a cinematic jump that keeps one note" });

            // 6. Neo-Riemannian moves of the current triad (one note moves, two stay).
            if (current.el.triad == Triad::Major)
            {
                cands.push_back ({ make (current.rootPc, Triad::Minor), "Neo-Riemannian", "Parallel: same root, major to minor - instant mood shift" });
                cands.push_back ({ make (current.rootPc + 4, Triad::Minor), "Neo-Riemannian", "Leading-tone move: one note slides a half step" });
            }
            else if (current.el.triad == Triad::Minor)
            {
                cands.push_back ({ make (current.rootPc, Triad::Major), "Neo-Riemannian", "Parallel: same root, minor to major - the sun comes out" });
                cands.push_back ({ make (current.rootPc + 8, Triad::Major), "Neo-Riemannian", "Leading-tone move: one note slides a half step" });
            }
        }

        // A sus chord wants to resolve on its own root.
        if (current.el.triad == Triad::Sus4 || current.el.triad == Triad::Sus2)
        {
            Chord r = current; r.el.triad = key.minor && wrapPc (current.rootPc - key.tonicPc) == 0 ? Triad::Minor : Triad::Major;
            if (! r.el.isValid()) r.el = {};
            r.el.bassInterval = 0;
            cands.push_back ({ r, "Resolution", "Resolves the sus: the held note falls into place" });
        }

        // ---------------------------------------------------------- score
        Chord cur = current; cur.el.bassInterval = 0;
        const Function fCur = functionOf (cur, key);
        const double tCur = tensionOf (cur, key);
        const double bCur = brightnessOf (cur, key);
        const int ivCur = iv (cur, key);
        const bool curInKey = inKey (cur, key);
        const std::string curRoman = romanNumeral (cur, key);

        std::map<std::pair<int, PcMask>, size_t> seen;
        for (auto& cd : cands)
        {
            auto& c = cd.c;
            if (! c.el.isValid()) continue;
            if (c.mask() == cur.mask()) continue;
            const auto keyId = std::make_pair (c.rootPc, c.mask());
            if (seen.count (keyId)) continue;
            seen[keyId] = out.size();

            Suggestion s;
            s.chord = c;
            s.kind = cd.kind;
            s.roman = romanNumeral (c, key);
            s.function = functionOf (c, key);
            s.tension = tensionOf (c, key);
            s.brightness = brightnessOf (c, key);
            s.shared = sharedNotes (cur, c);
            s.motion = voiceMotion (cur, c);
            const bool diatonic = inKey (c, key);
            if (diatonic) s.kind = "In key";
            else if (secondaryTarget (c, key) < 0 && s.kind == "Chromatic mediant")
            {
                // A colour chord that is simply the parallel key's own chord reads better as "borrowed".
                const Key parallel { key.tonicPc, ! key.minor };
                if (inKey (c, parallel)) { s.kind = "Borrowed"; cd.note = borrowedColour (wrapPc (c.rootPc - key.tonicPc), key.minor); }
            }

            const int ivNew = iv (c, key);
            double prior = curInKey && diatonic ? popPrior (ivCur, ivNew, key.minor) : 0.0;
            // Dominant-function chords resolve home; secondary dominants resolve to their target.
            if (fCur == Function::Dominant && ivNew == 0) prior = std::max (prior, 0.45);
            if (const int tgt = secondaryTarget (cur, key); tgt >= 0 && ivNew == tgt) prior = std::max (prior, 0.55);
            if (ivCur == 1 && isDominantSeventh (cur) && ivNew == 0) prior = std::max (prior, 0.5);
            double flow = flowScore (fCur, s.function);
            if (const int tgt = secondaryTarget (c, key); tgt >= 0) flow = 0.8;   // points somewhere

            const bool colour = ! diatonic;
            const double dt = s.tension - tCur, db = s.brightness - bCur;
            bool recentlyUsed = false;
            for (size_t r = recent.size() > 4 ? recent.size() - 4 : 0; r < recent.size(); ++r)
                recentlyUsed |= recent[r].mask() == c.mask();

            // Same root with a note added (C -> C7) is a variation, not a new chord: keep it lower.
            const bool sameRoot = c.rootPc == cur.rootPc && cd.kind != "Neo-Riemannian" && cd.kind != "Borrowed" && cd.kind != "Resolution";
            const double base = 2.0 * prior + 1.0 * flow + 0.25 * s.shared - 0.06 * s.motion - (colour ? 0.6 : 0.0) - (sameRoot ? 0.8 : 0.0);
            double sc = base;
            switch (opt.direction)
            {
                case Direction::Natural:  sc = base + (recentlyUsed ? 0.15 : 0.0); break;
                case Direction::Home:     sc = 0.6 * base + 2.5 * (1.0 - s.tension) + (ivNew == 0 && ! colour ? 1.2 : 0.0)
                                               + (fCur == Function::Dominant && s.function == Function::Tonic ? 0.6 : 0.0); break;
                case Direction::Tension:  sc = 0.6 * base + 2.5 * s.tension + 1.0 * std::max (0.0, dt) + (s.function == Function::Dominant ? 0.4 : 0.0); break;
                case Direction::Lift:     sc = 0.5 * base + 2.4 * db + (c.el.triad == Triad::Major ? 0.4 : 0.0); break;
                case Direction::Darker:   sc = 0.5 * base - 2.4 * db + (c.el.hasMinorThird() || cd.kind == "Borrowed" ? 0.4 : 0.0); break;
                case Direction::Smooth:   sc = 0.9 * s.shared - 0.3 * s.motion + 1.0 * prior + (colour ? -0.2 : 0.0) - (sameRoot ? 1.2 : 0.0); break;
                case Direction::Surprise: sc = (colour ? 1.6 : 0.0) - (sameRoot ? 1.0 : 0.0) + 0.5 * s.shared - 0.05 * s.motion + 0.6 * (0.5 - prior) - (recentlyUsed ? 0.6 : 0.0); break;
                case Direction::Count: break;
            }
            s.score = sc;

            // ---------------------------------------------------- why
            std::vector<std::string> why;
            if (const int tgt = secondaryTarget (c, key); tgt >= 0)
            {
                Chord target; target.valid = true; target.rootPc = wrapPc (key.tonicPc + tgt);
                why.push_back ("Points at " + pcName (target.rootPc, keyPrefersFlats (key.tonicPc, key.minor)) + ": a strong push into it next");
            }
            else if (! cd.note.empty() && colour) why.push_back (cd.note);
            if (fCur == Function::Dominant && ivNew == 0 && ! colour) why.push_back ("Resolves the tension straight home");
            if (prior >= 0.24 && ! curRoman.empty()) why.push_back ("One of the most common moves after " + curRoman);
            const int rootGap = std::min (wrapPc (c.rootPc - cur.rootPc), wrapPc (cur.rootPc - c.rootPc));
            if (s.shared >= 2 && (rootGap == 3 || rootGap == 4) && ! colour) why.push_back ("A third away: shares two notes, very smooth");
            if (why.empty())
            {
                if (fCur == Function::Tonic && s.function == Function::Predominant) why.push_back ("Steps away from home and gets things moving");
                else if (s.function == Function::Dominant) why.push_back ("Builds the pull back to home");
                else if (fCur == Function::Predominant && s.function == Function::Tonic) why.push_back ("Plagal move: a soft, 'amen' way home");
                else if (s.function == Function::Tonic) why.push_back ("Settles: a restful chord in the key");
                else if (s.shared >= 2) why.push_back ("Shares " + std::to_string (s.shared) + " notes with what's playing");
                else why.push_back ("Fresh colour from the key");
            }
            s.why = why.front();
            if (why.size() > 1 && why[1] != why[0]) s.why += ". " + why[1];
            out.push_back (s);
        }

        std::stable_sort (out.begin(), out.end(), [] (const Suggestion& a, const Suggestion& b) { return a.score > b.score; });
        if ((int) out.size() > opt.count) out.resize ((size_t) opt.count);
        return out;
    }
}
