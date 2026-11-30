#include "Voicer.h"
#include <algorithm>
#include <functional>
#include <map>
#include <mutex>
#include <tuple>

namespace hm
{
    const char* instrumentName (Instrument i)
    {
        switch (i)
        {
            case Instrument::Keys:           return "Keys";
            case Instrument::ElectricGuitar: return "Electric Guitar";
            case Instrument::AcousticGuitar: return "Acoustic Guitar";
            case Instrument::Bass:           return "Bass";
            case Instrument::Pad:            return "Pad / Strings";
        }
        return "";
    }

    namespace
    {
        int lowestAtOrAbove (int pc, int floor)
        {
            int n = floor + wrapPc (pc - floor);
            return n;
        }

        // How much each chord tone matters, by interval above the root.
        int toneWeight (int interval, const Elements& e)
        {
            switch (wrapPc (interval))
            {
                case 0: return 6;
                case 3: case 4: return e.triad == Triad::Minor || e.triad == Triad::Dim || e.triad == Triad::Major || e.triad == Triad::Aug ? 9 : 5;
                case 7: return e.triad == Triad::Power ? 9 : 1;   // the 5th is the first thing players drop
                case 6: case 8: return e.triad == Triad::Dim || e.triad == Triad::Aug ? 8 : 5;
                case 9: case 10: case 11: return 7;
                default: return 5;   // 9ths, 11ths, sus notes
            }
        }

        Voicing guitarPower (const Chord& c)
        {
            Voicing v;
            v.isGuitar = true;
            // Root on the low E or A string, whichever is lower on the neck.
            const int fE = wrapPc (c.rootPc - 4);           // fret on low E (E = pc 4)
            const int fA = wrapPc (c.rootPc - 9);           // fret on A
            const int s = fE <= fA + 1 ? 0 : 1;
            const int f = s == 0 ? fE : fA;
            v.frets[(size_t) s] = f;
            v.frets[(size_t) s + 1] = f + 2;
            v.frets[(size_t) s + 2] = f + 2;
            v.baseFret = f;
            for (int i = 0; i < 6; ++i)
                if (v.frets[(size_t) i] >= 0) v.notes.push_back (guitarTuning[(size_t) i] + v.frets[(size_t) i]);
            if (c.el.bassInterval != 0)   // power chord over a different bass: put it below on the low E
            {
                v.notes.insert (v.notes.begin(), lowestAtOrAbove (c.bassPc(), 40));
                std::sort (v.notes.begin(), v.notes.end());
            }
            return v;
        }

        Voicing guitarSearch (const Chord& c, bool acoustic)
        {
            const auto ivs = c.el.intervals();
            const int nTones = (int) c.pcs().size();
            std::array<int, 12> weight {};   // per pitch class
            for (int iv : ivs)
                weight[(size_t) wrapPc (c.rootPc + iv)] = std::max (weight[(size_t) wrapPc (c.rootPc + iv)], toneWeight (iv, c.el));
            const int bass = c.bassPc();
            if (weight[(size_t) bass] == 0) weight[(size_t) bass] = 6;   // a non-chord slash bass still counts

            Voicing best;
            double bestScore = -1e9;

            for (int pos = 0; pos <= 12; ++pos)
            {
                // Allowed frets in this hand position.
                std::array<std::vector<int>, 6> opts;
                for (int s = 0; s < 6; ++s)
                {
                    opts[(size_t) s].push_back (-1);
                    for (int f = 0; f <= pos + 3; ++f)
                    {
                        if (f != 0 && f < std::max (1, pos)) continue;
                        if (f == 0 && pos > 4) continue;            // open strings only near the nut
                        if (weight[(size_t) wrapPc (guitarTuning[(size_t) s] + f)] > 0)
                            opts[(size_t) s].push_back (f);
                    }
                }

                std::array<int, 6> fr {};
                auto evaluate = [&]
                {
                    int lowest = -1, highest = -1, sounding = 0, interiorMutes = 0;
                    for (int s = 0; s < 6; ++s)
                        if (fr[(size_t) s] >= 0) { if (lowest < 0) lowest = s; highest = s; ++sounding; }
                    if (sounding < std::min (3, nTones + 1) && ! (sounding >= 2 && nTones <= 2)) return;
                    for (int s = lowest; s <= highest; ++s) if (fr[(size_t) s] < 0) ++interiorMutes;
                    if (interiorMutes > 1) return;
                    if (wrapPc (guitarTuning[(size_t) lowest] + fr[(size_t) lowest]) != bass) return;

                    // Hand shape: span and finger count.
                    int minF = 99, maxF = -1, fretted = 0;
                    for (int s = 0; s < 6; ++s)
                        if (fr[(size_t) s] > 0) { minF = std::min (minF, fr[(size_t) s]); maxF = std::max (maxF, fr[(size_t) s]); ++fretted; }
                    if (fretted > 0 && maxF - minF > 3) return;
                    if (fretted > 4)
                    {
                        int onMin = 0;
                        for (int s = 0; s < 6; ++s) if (fr[(size_t) s] == minF) ++onMin;
                        if (onMin < 2 || fretted - onMin > 3) return;   // needs a barre
                    }

                    std::array<int, 12> count {};
                    for (int s = 0; s < 6; ++s)
                        if (fr[(size_t) s] >= 0) ++count[(size_t) wrapPc (guitarTuning[(size_t) s] + fr[(size_t) s])];

                    double score = 0.0;
                    for (int pc = 0; pc < 12; ++pc)
                    {
                        if (weight[(size_t) pc] == 0) continue;
                        if (count[(size_t) pc] > 0) score += weight[(size_t) pc] * 3.0;
                        else if (weight[(size_t) pc] >= 7) score -= 20.0;   // missing an essential tone
                        const int iv = wrapPc (pc - c.rootPc);
                        const bool coreTone = iv == 0 || iv == 7 || ((iv == 3 || iv == 4) && c.el.triad != Triad::Sus2 && c.el.triad != Triad::Sus4);
                        if (count[(size_t) pc] > 1 && ! coreTone)
                            score -= 2.5 * (count[(size_t) pc] - 1);        // doubled colour notes sound muddy
                    }
                    score += sounding * 2.0 - interiorMutes * 5.0;
                    // The same pitch on two strings wastes a string.
                    for (int a = 0; a < 6; ++a)
                        for (int b = a + 1; b < 6; ++b)
                            if (fr[(size_t) a] >= 0 && fr[(size_t) b] >= 0
                                && guitarTuning[(size_t) a] + fr[(size_t) a] == guitarTuning[(size_t) b] + fr[(size_t) b])
                                score -= 5.0;
                    // Close low intervals sound muddy: penalise a 3rd or smaller between the two lowest strings below D3.
                    if (highest > lowest)
                    {
                        int second = lowest + 1;
                        while (second <= highest && fr[(size_t) second] < 0) ++second;
                        if (second <= highest)
                        {
                            const int n1 = guitarTuning[(size_t) lowest] + fr[(size_t) lowest];
                            const int n2 = guitarTuning[(size_t) second] + fr[(size_t) second];
                            if (n1 < 50 && n2 - n1 < 5) score -= 4.0;
                        }
                    }
                    score -= acoustic ? pos * 1.5 : std::max (0, pos - 7) * 0.8 + pos * 0.15;
                    for (int s = 0; s < 6; ++s) if (fr[(size_t) s] == 0) score += acoustic ? 2.5 : 0.3;

                    if (score > bestScore)
                    {
                        bestScore = score;
                        best = {};
                        best.isGuitar = true;
                        best.frets = fr;
                        best.baseFret = fretted > 0 ? minF : 0;
                        for (int s = 0; s < 6; ++s)
                            if (fr[(size_t) s] >= 0) best.notes.push_back (guitarTuning[(size_t) s] + fr[(size_t) s]);
                    }
                };

                // Depth-first over the six strings.
                std::function<void (int)> rec = [&] (int s)
                {
                    if (s == 6) { evaluate(); return; }
                    for (int f : opts[(size_t) s]) { fr[(size_t) s] = f; rec (s + 1); }
                };
                rec (0);
            }

            if (best.notes.empty())
            {
                // Nothing playable (very dense chord): fall back to a keys-style voicing in guitar range.
                best.isGuitar = false;
                int n = lowestAtOrAbove (bass, 40);
                best.notes.push_back (n);
                for (int iv : ivs)
                {
                    const int pc = wrapPc (c.rootPc + iv);
                    if (pc == bass) continue;
                    best.notes.push_back (lowestAtOrAbove (pc, 52));
                }
                std::sort (best.notes.begin(), best.notes.end());
            }
            return best;
        }

        Voicing keys (const Chord& c, Spread spread, bool pad)
        {
            Voicing v;
            const int bass = c.bassPc();
            const int bassNote = lowestAtOrAbove (bass, pad ? 36 : 40);
            v.notes.push_back (bassNote);

            auto pcs = c.pcs();
            std::vector<int> upper;
            for (int pc : pcs)
                if (pc != bass || pcs.size() <= 3) upper.push_back (pc);
            // Thin out big chords: the 5th goes first when there are more than 5 upper notes.
            if (upper.size() > 5)
                upper.erase (std::remove (upper.begin(), upper.end(), wrapPc (c.rootPc + 7)), upper.end());

            std::vector<int> right;
            const int floor = pad ? 55 : 57;
            for (int pc : upper) right.push_back (lowestAtOrAbove (pc, floor));
            std::sort (right.begin(), right.end());

            if (spread == Spread::Open && right.size() >= 3)
            {
                // Drop-2: second note from the top goes down an octave.
                right[right.size() - 2] -= 12;
                if (right[right.size() - 2] <= bassNote) right[right.size() - 2] += 12;
                std::sort (right.begin(), right.end());
            }
            else if (spread == Spread::Wide)
            {
                // Root + 5th low, colour notes high.
                std::vector<int> wide;
                const int fifth = wrapPc (c.rootPc + (c.el.triad == Triad::Dim ? 6 : c.el.triad == Triad::Aug ? 8 : 7));
                if (fifth != bass) wide.push_back (lowestAtOrAbove (fifth, bassNote + 1));
                if (c.rootPc != bass) wide.push_back (lowestAtOrAbove (c.rootPc, bassNote + 1));
                for (int pc : upper)
                    if (pc != fifth && pc != c.rootPc) wide.push_back (lowestAtOrAbove (pc, pad ? 62 : 60));
                if (pad) wide.push_back (lowestAtOrAbove (c.rootPc, 67));
                right = wide;
                std::sort (right.begin(), right.end());
            }
            for (int n : right) v.notes.push_back (n);
            std::sort (v.notes.begin(), v.notes.end());
            v.notes.erase (std::unique (v.notes.begin(), v.notes.end()), v.notes.end());
            return v;
        }
    }

    int bassNoteFor (const Chord& c, int octaveShift)
    {
        // Bass guitar: low E = 28. Sit between E (28) and D# (39).
        return lowestAtOrAbove (c.bassPc(), 28) + 12 * octaveShift;
    }

    Voicing voiceChord (const Chord& c, Instrument inst, Spread spread, int octaveShift)
    {
        Voicing v;
        if (! c.valid) return v;

        switch (inst)
        {
            case Instrument::Bass:
                v.notes.push_back (bassNoteFor (c, 0));
                break;
            case Instrument::ElectricGuitar:
            case Instrument::AcousticGuitar:
            {
                if (c.el.triad == Triad::Power) { v = guitarPower (c); break; }
                static std::mutex m;
                static std::map<std::tuple<int, int, PcMask, bool>, Voicing> cache;
                const auto key = std::make_tuple (c.rootPc, c.bassPc(), c.mask(), inst == Instrument::AcousticGuitar);
                {
                    std::lock_guard<std::mutex> l (m);
                    if (auto it = cache.find (key); it != cache.end()) { v = it->second; break; }
                }
                v = guitarSearch (c, inst == Instrument::AcousticGuitar);
                std::lock_guard<std::mutex> l (m);
                if (cache.size() > 2000) cache.clear();
                cache[key] = v;
                break;
            }
            case Instrument::Keys: v = keys (c, spread, false); break;
            case Instrument::Pad:  v = keys (c, spread == Spread::Close ? Spread::Wide : spread, true); break;
        }

        for (auto& n : v.notes)
            n = std::clamp (n + 12 * octaveShift, 0, 127);
        return v;
    }

    Voicing voiceLed (const Chord& c, Instrument inst, Spread spread, int octaveShift, const std::vector<int>& previous)
    {
        Voicing base = voiceChord (c, inst, spread, octaveShift);
        const bool keysLike = inst == Instrument::Keys || inst == Instrument::Pad;
        if (! keysLike || spread == Spread::Wide || previous.size() < 2 || base.notes.size() < 3) return base;

        // Right hand = everything above the bass note, on both sides.
        const int bassNote = base.notes.front();
        std::vector<int> prevRight (previous.begin() + 1, previous.end());
        std::vector<int> pcs;
        for (size_t i = 1; i < base.notes.size(); ++i) pcs.push_back (wrapPc (base.notes[i]));
        const int lowLimit = std::max (bassNote + 3, (inst == Instrument::Pad ? 50 : 52) + 12 * octaveShift);
        const int highLimit = (inst == Instrument::Pad ? 86 : 81) + 12 * octaveShift;
        const double prevCentre = [&] { double s = 0; for (int n : prevRight) s += n; return s / (double) prevRight.size(); }();

        auto cost = [&] (const std::vector<int>& cand)
        {
            // Each new note to its nearest previous note, plus a pull towards the same register.
            double total = 0.0;
            for (int n : cand)
            {
                int best = 127;
                for (int q : prevRight) best = std::min (best, std::abs (n - q));
                total += best;
            }
            double centre = 0; for (int n : cand) centre += n;
            centre /= (double) cand.size();
            return total + 0.5 * std::abs (centre - prevCentre);
        };

        std::vector<int> best = std::vector<int> (base.notes.begin() + 1, base.notes.end());
        double bestCost = cost (best);
        for (size_t start = 0; start < pcs.size(); ++start)
            for (int lowest = lowLimit; lowest < lowLimit + 12; ++lowest)
            {
                if (wrapPc (lowest) != pcs[start]) continue;
                // Close position from this note upwards.
                std::vector<int> cand { lowest };
                for (size_t k = 1; k < pcs.size(); ++k)
                {
                    const int pc = pcs[(start + k) % pcs.size()];
                    int n = cand.back() + 1;
                    while (wrapPc (n) != pc) ++n;
                    cand.push_back (n);
                }
                if (spread == Spread::Open && cand.size() >= 3)
                {
                    cand[cand.size() - 2] -= 12;
                    if (cand[cand.size() - 2] <= bassNote) cand[cand.size() - 2] += 12;
                    std::sort (cand.begin(), cand.end());
                }
                if (cand.back() > highLimit || cand.front() <= bassNote) continue;
                // Try it an octave lower too if that keeps it above the bass.
                for (int shift : { 0, -12 })
                {
                    std::vector<int> c2 = cand;
                    for (auto& n : c2) n += shift;
                    if (c2.front() < lowLimit) continue;
                    if (const double k = cost (c2); k < bestCost - 1e-9) { bestCost = k; best = c2; }
                }
            }

        base.notes.assign (1, bassNote);
        base.notes.insert (base.notes.end(), best.begin(), best.end());
        std::sort (base.notes.begin(), base.notes.end());
        base.notes.erase (std::unique (base.notes.begin(), base.notes.end()), base.notes.end());
        return base;
    }

    std::vector<int> scaleRun (const std::vector<int>& pcs, int rootPc, Instrument inst, int octaveShift)
    {
        std::vector<int> out;
        int start = inst == Instrument::Bass ? 28 : (inst == Instrument::ElectricGuitar || inst == Instrument::AcousticGuitar ? 52 : 60);
        start = lowestAtOrAbove (rootPc, start);
        std::vector<int> steps;
        for (int pc : pcs) steps.push_back (wrapPc (pc - rootPc));
        std::sort (steps.begin(), steps.end());
        steps.erase (std::unique (steps.begin(), steps.end()), steps.end());
        for (int s : steps) out.push_back (start + s);
        out.push_back (start + 12);
        for (auto& n : out) n = std::clamp (n + 12 * octaveShift, 0, 127);
        return out;
    }
}
