#include "Patterns.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hm
{
    Family familyOf (Instrument i)
    {
        switch (i)
        {
            case Instrument::Bass: return Family::Bass;
            case Instrument::ElectricGuitar: case Instrument::AcousticGuitar: return Family::Guitar;
            case Instrument::Keys: case Instrument::Pad: return Family::Keys;
        }
        return Family::Keys;
    }

    namespace
    {
        const std::vector<PatternDef>& defs()
        {
            static const std::vector<PatternDef> d {
                { "Block chord",               Family::Keys,   "The chord held for the whole length" },
                { "Block whole notes",         Family::Keys,   "Chord struck on every bar" },
                { "Pulse 8ths",                Family::Keys,   "Pop/EDM pulse: chord on every 8th, bass held" },
                { "Broken ballad",             Family::Keys,   "Bass note then the chord rolled in 8ths" },
                { "Alberti",                   Family::Keys,   "Classical low-high-middle-high 8ths" },
                { "Offbeat stabs",             Family::Keys,   "Reggae/ska skank on the 'and's" },
                { "Gospel rhythm",             Family::Keys,   "Syncopated church comping with a pickup" },

                { "Block chord",               Family::Guitar, "One strum, let it ring" },
                { "Pop strum D-D-U-U-D-U",     Family::Guitar, "The classic acoustic pop strum" },
                { "Arp up 8ths",               Family::Guitar, "Pick each string low to high" },
                { "Arp up-down 8ths",          Family::Guitar, "Low to high and back down" },
                { "Broken ballad 8ths",        Family::Guitar, "Bass string then the top strings rolling" },
                { "Travis pick",               Family::Guitar, "Thumb alternates bass strings, fingers on top" },
                { "Arp up 16ths (ambient)",    Family::Guitar, "Fast top-string arpeggio, great with delay" },
                { "Power 8ths (palm mute)",    Family::Guitar, "Low strings chugging 8ths" },
                { "Funk chops 16ths",          Family::Guitar, "Short top-string stabs on the 16ths" },

                { "Block chord",               Family::Bass,   "Root held for the whole length" },
                { "Whole notes",               Family::Bass,   "Root once per bar" },
                { "Root quarters",             Family::Bass,   "Root on every beat" },
                { "Root 8ths",                 Family::Bass,   "Driving rock/pop 8ths" },
                { "Root-5th",                  Family::Bass,   "Two-feel: root then 5th" },
                { "Root-5th-octave",           Family::Bass,   "Root, 5th, octave, 5th" },
                { "Octave pump 8ths",          Family::Bass,   "Disco/dance octave jumps" },
                { "Chord tones up",            Family::Bass,   "Root, 3rd, 5th, 7th" },
                { "Walking quarters",          Family::Bass,   "Jazz walk with an approach note into the next chord" },
                { "Funk 16ths",                Family::Bass,   "Syncopated funk line with octaves and b7" },
                { "Pedal 16ths",               Family::Bass,   "Dark driving 16ths on the root" },
                { "Half-time ballad",          Family::Bass,   "Long root, 5th pickup" },
            };
            return d;
        }

        struct Out
        {
            std::vector<NoteEvent>& ev;
            double limit;
            void add (double beat, double len, int note, int vel)
            {
                if (beat >= limit - 1e-9 || note < 0 || note > 127) return;
                len = std::min (len, limit - beat);
                ev.push_back ({ beat, std::max (len, 0.05), note, std::clamp (vel, 1, 127) });
            }
            void strum (double beat, double len, const std::vector<int>& notes, bool down, int vel)
            {
                const double step = 0.025;   // ~12 ms at 120 BPM between strings
                for (size_t i = 0; i < notes.size(); ++i)
                {
                    const size_t idx = down ? i : notes.size() - 1 - i;
                    add (beat + step * (double) i, len - step * (double) i, notes[idx], vel - (int) i * 2);
                }
            }
        };

        // Upper part of a voicing for patterns that separate bass and chord.
        std::vector<int> upperOf (const std::vector<int>& v)
        {
            if (v.size() <= 1) return v;
            return { v.begin() + 1, v.end() };
        }

        int pick (const std::vector<int>& v, int idx)
        {
            if (v.empty()) return -1;
            idx = std::clamp (idx, 0, (int) v.size() - 1);
            return v[(size_t) idx];
        }

        // Repeat a cell of `cellBeats` until `limit`.
        template <typename Fn>
        void repeat (double cellBeats, double limit, Fn&& fn)
        {
            int k = 0;
            for (double t = 0.0; t < limit - 1e-9; t += cellBeats, ++k)
                fn (t, k);
        }
    }

    std::vector<const PatternDef*> patternsFor (Family f)
    {
        std::vector<const PatternDef*> out;
        for (const auto& d : defs())
            if (d.family == f) out.push_back (&d);
        return out;
    }

    const PatternDef* findPattern (const std::string& name, Family f)
    {
        for (const auto& d : defs())
            if (d.family == f && name == d.name) return &d;
        return nullptr;
    }

    std::vector<NoteEvent> renderPattern (const PatternDef& p, const PatternContext& ctx)
    {
        std::vector<NoteEvent> ev;
        if (! ctx.chord.valid) return ev;

        const double L = ctx.lengthBeats;
        const double bar = ctx.beatsPerBar > 0 ? ctx.beatsPerBar : 4.0;
        Out o { ev, L };
        const std::string n = p.name;

        if (p.family == Family::Bass)
        {
            const auto& c = ctx.chord;
            const int r = bassNoteFor (c, ctx.octaveShift);
            const int fifthIv = c.el.triad == Triad::Dim ? 6 : c.el.triad == Triad::Aug ? 8 : 7;
            int fifth = r + fifthIv;
            if (fifth > 47 + 12 * ctx.octaveShift) fifth -= 12;
            const int oct = r + 12;
            int thirdIv = 4;
            switch (c.el.triad)
            {
                case Triad::Minor: case Triad::Dim: thirdIv = 3; break;
                case Triad::Sus2: thirdIv = 2; break;
                case Triad::Sus4: thirdIv = 5; break;
                case Triad::Power: thirdIv = 7; break;
                case Triad::Major: case Triad::Aug: break;
            }
            // Intervals are from the root; if a slash bass is in use, measure from the root note above it.
            const int rootNote = r - c.el.bassInterval + (c.el.bassInterval > 0 ? 12 : 0);
            const int third = c.el.bassInterval == 0 ? r + thirdIv : rootNote + thirdIv;
            int sevIv = 12;
            if (c.el.seventh == Seventh::Flat7) sevIv = 10;
            else if (c.el.seventh == Seventh::Maj7) sevIv = 11;
            else if (c.el.seventh == Seventh::Sixth || c.el.seventh == Seventh::Dim7) sevIv = 9;
            const int sev = c.el.bassInterval == 0 ? r + sevIv : rootNote + sevIv;
            const int nextBass = ctx.next.valid ? bassNoteFor (ctx.next, ctx.octaveShift) : r;

            if (n == "Block chord")            o.add (0, L, r, 100);
            else if (n == "Whole notes")       repeat (bar, L, [&] (double t, int) { o.add (t, bar * 0.95, r, 100); });
            else if (n == "Root quarters")     repeat (1.0, L, [&] (double t, int k) { o.add (t, 0.9, r, k % 2 ? 88 : 100); });
            else if (n == "Root 8ths")         repeat (0.5, L, [&] (double t, int k) { o.add (t, 0.45, r, k % 2 ? 84 : 102); });
            else if (n == "Root-5th")          repeat (bar, L, [&] (double t, int) { o.add (t, bar / 2 * 0.9, r, 100); o.add (t + bar / 2, bar / 2 * 0.9, fifth, 92); });
            else if (n == "Root-5th-octave")   repeat (4.0, L, [&] (double t, int) { o.add (t, 0.9, r, 100); o.add (t + 1, 0.9, fifth, 90); o.add (t + 2, 0.9, oct, 95); o.add (t + 3, 0.9, fifth, 88); });
            else if (n == "Octave pump 8ths")  repeat (0.5, L, [&] (double t, int k) { o.add (t, 0.4, k % 2 ? oct : r, k % 2 ? 92 : 105); });
            else if (n == "Chord tones up")    repeat (4.0, L, [&] (double t, int) { o.add (t, 0.9, r, 100); o.add (t + 1, 0.9, third, 90); o.add (t + 2, 0.9, fifth, 94); o.add (t + 3, 0.9, sev, 88); });
            else if (n == "Walking quarters")
            {
                repeat (4.0, L, [&] (double t, int)
                {
                    o.add (t, 0.95, r, 100);
                    o.add (t + 1, 0.95, third, 90);
                    o.add (t + 2, 0.95, fifth, 94);
                    // Last beat of the chord: a half step below the next bass note (or above if that's out of range).
                    const bool lastCell = t + 4.0 >= L - 1e-9;
                    int target = lastCell ? nextBass : r;
                    int approach = target - 1;
                    if (approach < 28 + 12 * ctx.octaveShift) approach = target + 1;
                    o.add (t + 3, 0.95, lastCell ? approach : sev, 86);
                });
            }
            else if (n == "Funk 16ths")
            {
                const int b7 = c.el.seventh == Seventh::None ? fifth : r + (sevIv == 12 ? 10 : sevIv);
                repeat (4.0, L, [&] (double t, int)
                {
                    o.add (t + 0.0, 0.22, r, 110);
                    o.add (t + 0.75, 0.2, r, 80);
                    o.add (t + 1.0, 0.2, oct, 100);
                    o.add (t + 1.5, 0.2, b7, 90);
                    o.add (t + 2.0, 0.22, r, 108);
                    o.add (t + 2.75, 0.2, fifth, 84);
                    o.add (t + 3.25, 0.2, oct, 96);
                    o.add (t + 3.5, 0.2, b7, 88);
                });
            }
            else if (n == "Pedal 16ths")       repeat (0.25, L, [&] (double t, int k) { o.add (t, 0.2, r, k % 4 == 0 ? 112 : 78); });
            else if (n == "Half-time ballad")  repeat (4.0, L, [&] (double t, int) { o.add (t, 2.9, r, 100); o.add (t + 3, 0.9, fifth, 86); });
            else                               o.add (0, L, r, 100);

            std::sort (ev.begin(), ev.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.beat < b.beat; });
            return ev;
        }

        const auto v = voiceLed (ctx.chord, ctx.instrument, ctx.spread, ctx.octaveShift, ctx.previous).notes;
        if (v.empty()) return ev;
        const int nv = (int) v.size();

        if (p.family == Family::Guitar)
        {
            std::vector<int> top (v.end() - std::min (nv, 4), v.end());
            if (n == "Block chord") o.strum (0, L, v, true, 100);
            else if (n == "Pop strum D-D-U-U-D-U")
            {
                repeat (4.0, L, [&] (double t, int)
                {
                    o.strum (t + 0.0, 0.95, v, true, 104);
                    o.strum (t + 1.0, 0.5, v, true, 92);
                    o.strum (t + 1.5, 0.5, top, false, 78);
                    o.strum (t + 2.5, 0.5, top, false, 80);
                    o.strum (t + 3.0, 0.5, v, true, 96);
                    o.strum (t + 3.5, 0.5, top, false, 78);
                });
            }
            else if (n == "Arp up 8ths")       repeat (0.5, L, [&] (double t, int k) { o.add (t, 0.9, v[(size_t) (k % nv)], k % nv == 0 ? 100 : 86); });
            else if (n == "Arp up-down 8ths")
            {
                std::vector<int> seq;
                for (int i = 0; i < nv; ++i) seq.push_back (i);
                for (int i = nv - 2; i >= 1; --i) seq.push_back (i);
                repeat (0.5, L, [&] (double t, int k) { const int i = seq[(size_t) k % seq.size()]; o.add (t, 0.9, v[(size_t) i], i == 0 ? 100 : 86); });
            }
            else if (n == "Broken ballad 8ths")
            {
                static const int seq[8] = { 0, 2, 3, 4, 3, 2, 3, 4 };
                repeat (0.5, L, [&] (double t, int k)
                {
                    const int s = seq[k % 8];
                    const int idx = s == 0 ? 0 : 1 + (s - 1) % std::max (1, nv - 1);
                    o.add (t, s == 0 ? 1.9 : 0.95, pick (v, idx), s == 0 ? 100 : 84);
                });
            }
            else if (n == "Travis pick")
            {
                const int alt = pick (v, std::min (2, nv - 1));
                repeat (4.0, L, [&] (double t, int)
                {
                    o.add (t + 0, 0.9, v[0], 100);   o.add (t + 0.5, 0.45, pick (v, nv - 1), 80);
                    o.add (t + 1, 0.9, alt, 92);     o.add (t + 1.5, 0.45, pick (v, nv - 2), 78);
                    o.add (t + 2, 0.9, v[0], 96);    o.add (t + 2.5, 0.45, pick (v, nv - 1), 80);
                    o.add (t + 3, 0.9, alt, 90);     o.add (t + 3.5, 0.45, pick (v, nv - 2), 76);
                });
            }
            else if (n == "Arp up 16ths (ambient)")
            {
                std::vector<int> seq (v.end() - std::min (nv, 3), v.end());
                seq.push_back (seq.front() + 12);
                repeat (0.25, L, [&] (double t, int k) { o.add (t, 0.5, seq[(size_t) k % seq.size()], k % 4 == 0 ? 96 : 76); });
            }
            else if (n == "Power 8ths (palm mute)")
            {
                std::vector<int> low (v.begin(), v.begin() + std::min (nv, 3));
                repeat (0.5, L, [&] (double t, int k) { o.strum (t, 0.3, low, true, k % 2 ? 88 : 108); });
            }
            else if (n == "Funk chops 16ths")
            {
                std::vector<int> chop (v.end() - std::min (nv, 3), v.end());
                static const double hits[] = { 0.0, 0.75, 1.5, 2.25, 2.5, 3.25, 3.75 };
                repeat (4.0, L, [&] (double t, int) { for (double h : hits) o.strum (t + h, 0.14, chop, true, h < 0.01 ? 108 : 90); });
            }
            else o.strum (0, L, v, true, 100);
        }
        else   // Keys / Pad
        {
            const auto up = upperOf (v);
            const int b = v.front();
            auto chordAt = [&] (double t, double len, const std::vector<int>& notes, int vel)
            {
                for (int x : notes) o.add (t, len, x, vel);
            };

            if (n == "Block chord")              chordAt (0, L, v, 96);
            else if (n == "Block whole notes")   repeat (bar, L, [&] (double t, int) { chordAt (t, bar * 0.97, v, 96); });
            else if (n == "Pulse 8ths")
            {
                repeat (bar, L, [&] (double t, int) { o.add (t, bar * 0.97, b, 96); });
                repeat (0.5, L, [&] (double t, int k) { chordAt (t, 0.4, up, k % 2 ? 76 : 94); });
            }
            else if (n == "Broken ballad")
            {
                repeat (bar, L, [&] (double t, int) { o.add (t, bar * 0.97, b, 96); });
                const int nu = (int) up.size();
                repeat (0.5, L, [&] (double t, int k)
                {
                    if (k % 8 == 0 || nu == 0) return;
                    const int step = (k % 8) - 1;   // 0..6
                    const int idx = step < nu ? step : std::max (0, 2 * nu - 2 - step);
                    o.add (t, 0.9, up[(size_t) std::clamp (idx, 0, nu - 1)], 82);
                });
            }
            else if (n == "Alberti")
            {
                repeat (bar, L, [&] (double t, int) { o.add (t, bar * 0.97, b, 90); });
                const int lo = pick (up, 0), mid = pick (up, (int) up.size() / 2), hi = pick (up, (int) up.size() - 1);
                const int seq[4] = { lo, hi, mid, hi };
                repeat (0.5, L, [&] (double t, int k) { o.add (t, 0.45, seq[k % 4], k % 4 == 0 ? 92 : 78); });
            }
            else if (n == "Offbeat stabs")
            {
                repeat (2.0, L, [&] (double t, int) { o.add (t, 0.9, b, 96); });
                repeat (1.0, L, [&] (double t, int) { chordAt (t + 0.5, 0.25, up, 92); });
            }
            else if (n == "Gospel rhythm")
            {
                repeat (4.0, L, [&] (double t, int)
                {
                    o.add (t, 1.4, b, 100);
                    chordAt (t + 0.0, 0.7, up, 98);
                    chordAt (t + 1.5, 0.4, up, 84);
                    chordAt (t + 2.0, 0.9, up, 94);
                    o.add (t + 2.0, 0.9, b, 92);
                    chordAt (t + 3.5, 0.45, up, 88);
                });
            }
            else chordAt (0, L, v, 96);
        }

        std::sort (ev.begin(), ev.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.beat < b.beat; });
        return ev;
    }

    std::vector<NoteEvent> renderProgression (const PatternDef& p, const std::vector<TimedChord>& chords,
                                              Instrument inst, Spread spread, int octaveShift, double beatsPerBar)
    {
        std::vector<NoteEvent> all;
        double t = 0.0;
        std::vector<int> previous;
        for (size_t i = 0; i < chords.size(); ++i)
        {
            PatternContext ctx;
            ctx.chord = chords[i].chord;
            ctx.instrument = inst;
            ctx.spread = spread;
            ctx.octaveShift = octaveShift;
            ctx.lengthBeats = chords[i].lengthBeats;
            ctx.beatsPerBar = beatsPerBar;
            ctx.next = chords[(i + 1) % chords.size()].chord;
            ctx.previous = previous;
            previous = voiceLed (ctx.chord, inst, spread, octaveShift, previous).notes;
            for (auto e : renderPattern (p, ctx))
            {
                e.beat += t;
                all.push_back (e);
            }
            t += chords[i].lengthBeats;
        }
        return all;
    }
}
