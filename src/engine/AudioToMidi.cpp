#include "AudioToMidi.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace gv
{
    int AudioToMidi::gmNoteFor (Drum d) noexcept
    {
        switch (d)
        {
            case Kick:      return 36;
            case Snare:     return 38;
            case ClosedHat: return 42;
            case OpenHat:   return 46;
            case numDrums:  break;
        }
        return 36;
    }

    juce::String AudioToMidi::drumName (Drum d)
    {
        switch (d)
        {
            case Kick:      return "kick";
            case Snare:     return "snare";
            case ClosedHat: return "hat";
            case OpenHat:   return "open hat";
            case numDrums:  break;
        }
        return {};
    }

    namespace
    {
        enum Band { Low = 0, Mid, High, numBands };
        constexpr int padFrames = 8;

        struct Bands
        {
            std::array<std::vector<float>, numBands> db;   // energy per frame, dB
            double fps = 0.0;
            int hop = 256;
        };

        float toDb (double energy) { return (float) (10.0 * std::log10 (energy + 1.0e-12)); }

        // Splits the audio into kick / snare / hat bands and measures each band's energy per frame.
        Bands analyse (const juce::AudioBuffer<float>& audio, double sr)
        {
            Bands b;
            b.hop = juce::jmax (64, (int) std::lround (sr * 0.0058));   // ~5.8 ms frames
            b.fps = sr / b.hop;

            // A little silence in front, so a hit right at the start still reads as a rise.
            const int len = juce::jmin (audio.getNumSamples(), (int) (AudioToMidi::maxSeconds * sr));
            const int n = len + padFrames * b.hop;
            const int chans = juce::jmax (1, audio.getNumChannels());
            std::vector<float> mono ((size_t) n, 0.0f);
            for (int c = 0; c < audio.getNumChannels(); ++c)
            {
                const float* src = audio.getReadPointer (c);
                for (int i = 0; i < len; ++i) mono[(size_t) (i + padFrames * b.hop)] += src[i] / (float) chans;
            }

            auto filtered = [&] (std::initializer_list<juce::IIRCoefficients> stages)
            {
                std::vector<float> x = mono;
                for (auto& co : stages)
                {
                    juce::IIRFilter f;
                    f.setCoefficients (co);
                    f.processSamples (x.data(), n);
                }
                return x;
            };

            const double nyq = sr * 0.45;
            std::array<std::vector<float>, numBands> sig {
                filtered ({ juce::IIRCoefficients::makeLowPass (sr, 110.0), juce::IIRCoefficients::makeLowPass (sr, 110.0) }),
                filtered ({ juce::IIRCoefficients::makeHighPass (sr, 180.0), juce::IIRCoefficients::makeHighPass (sr, 180.0),
                            juce::IIRCoefficients::makeLowPass (sr, juce::jmin (2500.0, nyq)) }),
                filtered ({ juce::IIRCoefficients::makeHighPass (sr, juce::jmin (7000.0, nyq * 0.8)),
                            juce::IIRCoefficients::makeHighPass (sr, juce::jmin (7000.0, nyq * 0.8)) })
            };

            const int frames = n / b.hop;
            for (int band = 0; band < numBands; ++band)
            {
                auto& out = b.db[(size_t) band];
                out.resize ((size_t) frames);
                for (int f = 0; f < frames; ++f)
                {
                    double e = 0.0;
                    const float* p = sig[(size_t) band].data() + (size_t) f * (size_t) b.hop;
                    for (int i = 0; i < b.hop; ++i) e += (double) p[i] * p[i];
                    out[(size_t) f] = (float) (e / b.hop);
                }

                // Low notes need a longer look: a 50 Hz kick only fits one cycle per 20 ms, so average
                // over a few frames or its ripple looks like new hits.
                const int span = band == Low ? 4 : band == Mid ? 2 : 1;
                std::vector<float> lin = out;
                for (int f = 0; f < frames; ++f)
                {
                    double e = 0.0; int cnt = 0;
                    for (int k = -(span - 1) / 2; k <= span / 2; ++k)
                        if (f + k >= 0 && f + k < frames) { e += lin[(size_t) (f + k)]; ++cnt; }
                    out[(size_t) f] = toDb (e / juce::jmax (1, cnt));
                }
            }
            return b;
        }

        float rise (const std::vector<float>& db, int f, float floorDb)
        {
            // Measured from a floor, so a band rising out of digital silence doesn't count as a huge jump.
            const float before = std::max (floorDb, std::min (db[(size_t) juce::jmax (0, f - 2)], db[(size_t) juce::jmax (0, f - 3)]));
            float peak = db[(size_t) f];
            for (int k = 1; k <= 2 && f + k < (int) db.size(); ++k) peak = std::max (peak, db[(size_t) (f + k)]);
            return peak - before;
        }

        float peakAfter (const std::vector<float>& db, int f, int span)
        {
            float peak = -300.0f;
            for (int k = 0; k <= span && f + k < (int) db.size(); ++k) peak = std::max (peak, db[(size_t) (f + k)]);
            return peak;
        }

        float median (std::vector<float> v, float fallback)
        {
            if (v.empty()) return fallback;
            std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
            return v[v.size() / 2];
        }

        float percentile (std::vector<float> v, float p)
        {
            if (v.empty()) return 0.0f;
            std::sort (v.begin(), v.end());
            return v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) std::lround (p * (float) (v.size() - 1)))];
        }

        struct Onset
        {
            int frame = 0;
            std::array<float, numBands> rise {}, level {}, rel {}, added {};   // added = energy the hit itself brought (dB)
        };
    }

    double AudioToMidi::estimateTempo (const std::vector<float>& odf, double fps, double duration, double hint)
    {
        // The DAW's tempo wins when the loop is a whole number of bars long at it (or at half/double it).
        if (hint > 20.0)
            for (double h : { hint, hint * 0.5, hint * 2.0 })
            {
                const double bars = duration * h / 240.0;
                if (h >= 50.0 && h <= 250.0 && bars >= 0.9 && std::abs (bars - std::round (bars)) < 0.02 * std::round (bars))
                    return h;
            }

        if (odf.size() < 16)
            return 120.0;

        std::vector<float> x = odf;
        const float mean = std::accumulate (x.begin(), x.end(), 0.0f) / (float) x.size();
        for (auto& v : x) v -= mean;

        auto ac = [&] (double lag)
        {
            // Autocorrelation at a fractional lag (linear interpolation), normalised by overlap.
            if (lag < 1.0 || lag >= (double) x.size() - 1) return 0.0;
            double s = 0.0;
            const int n = (int) x.size() - (int) std::ceil (lag) - 1;
            const int li = (int) lag;
            const double fr = lag - li;
            for (int i = 0; i < n; ++i)
                s += x[(size_t) i] * ((1.0 - fr) * x[(size_t) (i + li)] + fr * x[(size_t) (i + li + 1)]);
            return s / juce::jmax (1, n);
        };

        auto score = [&] (double bpm)
        {
            const double beat = 60.0 / bpm * fps;
            const double s = ac (beat) + 0.5 * ac (beat * 2.0) + 0.5 * ac (beat * 0.5) + 0.25 * ac (beat * 4.0);
            const double prior = 1.0 - 0.25 * std::abs (std::log2 (bpm / 115.0));   // most loops sit around 85-160
            return s * prior;
        };

        double best = 120.0, bestScore = -1.0e30;
        for (double bpm = 70.0; bpm <= 180.0; bpm += 0.5)
            if (const double s = score (bpm); s > bestScore) { bestScore = s; best = bpm; }

        // Loops are usually a whole number of bars long: if one of those tempos fits nearly as well, it's exact.
        double loopBest = 0.0, loopScore = -1.0e30;
        for (int bars : { 1, 2, 4, 8, 16, 32 })
        {
            const double bpm = bars * 4.0 * 60.0 / duration;
            if (bpm < 68.0 || bpm > 185.0) continue;
            if (const double s = score (bpm); s > loopScore) { loopScore = s; loopBest = bpm; }
        }
        if (loopBest > 0.0 && loopScore >= 0.5 * bestScore)
            best = loopBest;

        // Otherwise, of the detected tempo and its half/double, take the one nearest the hint.
        if (hint > 20.0 && std::abs (best - loopBest) > 1.0e-9)
        {
            double pick = best;
            for (double c : { best * 0.5, best * 2.0 })
                if (std::abs (std::log2 (c / hint)) < std::abs (std::log2 (pick / hint))) pick = c;
            best = pick;
        }
        return best;
    }

    AudioToMidi::Result AudioToMidi::transcribe (const juce::AudioBuffer<float>& audio, double sr, const Settings& s)
    {
        Result res;
        if (audio.getNumSamples() < (int) (sr * 0.1) || sr <= 0.0)
            return res;

        const auto b = analyse (audio, sr);
        const int frames = (int) b.db[0].size();
        const double duration = juce::jmin ((double) audio.getNumSamples() / sr, maxSeconds);
        const float sens = juce::jlimit (0.0f, 1.0f, s.sensitivity);

        // 1. Onset strength: how fast energy rises in each band, ignoring near-silence.
        std::array<float, numBands> bandMax {};
        for (int band = 0; band < numBands; ++band)
            bandMax[(size_t) band] = percentile (b.db[(size_t) band], 0.995f);

        std::vector<float> odf ((size_t) frames, 0.0f);
        for (int f = 2; f < frames; ++f)
            for (int band = 0; band < numBands; ++band)
            {
                const auto& db = b.db[(size_t) band];
                if (db[(size_t) f] < bandMax[(size_t) band] - 45.0f) continue;
                odf[(size_t) f] += std::max (0.0f, db[(size_t) f] - std::max (db[(size_t) (f - 2)], bandMax[(size_t) band] - 40.0f));
            }

        // 2. Peaks of the onset strength above a local threshold, at least 35 ms apart.
        const float delta = 4.0f + (1.0f - sens) * 6.0f;
        const int halfWin = (int) std::lround (0.12 * b.fps);
        const int minGap  = (int) std::lround (0.035 * b.fps);
        std::vector<Onset> onsets;
        for (int f = 2; f < frames - 1; ++f)
        {
            const float v = odf[(size_t) f];
            if (v < delta) continue;
            bool isMax = true;
            for (int k = -3; k <= 3 && isMax; ++k)
                if (k != 0 && f + k >= 0 && f + k < frames)
                    isMax = odf[(size_t) (f + k)] < v || (k > 0 && odf[(size_t) (f + k)] <= v);
            if (! isMax) continue;
            double local = 0.0; int cnt = 0;
            for (int k = -halfWin; k <= halfWin; ++k)
                if (f + k >= 0 && f + k < frames) { local += odf[(size_t) (f + k)]; ++cnt; }
            if (v < 1.3f * (float) (local / juce::jmax (1, cnt)) + 0.5f * delta) continue;
            if (! onsets.empty() && f - onsets.back().frame < minGap) continue;

            Onset o;
            o.frame = juce::jmax (0, f - 1);   // energy starts rising a frame before the peak of the rise
            for (int band = 0; band < numBands; ++band)
            {
                o.rise[(size_t) band]  = rise (b.db[(size_t) band], f, bandMax[(size_t) band] - 40.0f);
                o.level[(size_t) band] = peakAfter (b.db[(size_t) band], f, 3);
                const auto& db = b.db[(size_t) band];
                const double before = std::pow (10.0, std::min (db[(size_t) juce::jmax (0, f - 2)], db[(size_t) juce::jmax (0, f - 3)]) / 10.0);
                const double peak   = std::pow (10.0, o.level[(size_t) band] / 10.0);
                o.added[(size_t) band] = toDb (std::max (peak - before, peak * 1.0e-4));
            }
            onsets.push_back (o);
        }
        if (onsets.empty())
            return res;

        // Loudness of each band relative to its loudest hits.
        for (int band = 0; band < numBands; ++band)
        {
            std::vector<float> lv;
            for (auto& o : onsets) lv.push_back (o.level[(size_t) band]);
            const float top = percentile (lv, 0.95f);
            for (auto& o : onsets) o.rel[(size_t) band] = o.level[(size_t) band] - top;
        }

        // 3. Which drums each onset holds.
        const float minRise    = 5.0f - 2.0f * sens;
        const float kickQuiet  = -10.0f - 6.0f * sens;    // kicks are rarely played softly
        const float snareQuiet = -16.0f - 10.0f * sens;   // ghost notes
        const float hatQuiet   = -18.0f - 10.0f * sens;

        // How much "mid" a kick has in this recording (its beater click): snares sit well above it.
        std::vector<float> kickShape, hatShape;
        for (auto& o : onsets)
            if (o.rise[Low] >= minRise && o.rel[Low] >= kickQuiet)
                kickShape.push_back (o.added[Mid] - o.added[Low]);
        const float kickMidLow = kickShape.empty() ? -30.0f : percentile (kickShape, 0.3f);
        for (auto& o : onsets)
            if (o.rise[High] >= minRise && o.rise[Mid] < minRise && o.rise[Low] < minRise)
                hatShape.push_back (o.added[High] - o.added[Mid]);
        const float hatHighMid = median (hatShape, 15.0f);

        std::vector<Hit> hits;
        auto add = [&] (const Onset& o, Drum d, float rel)
        {
            Hit h;
            h.seconds  = (o.frame - padFrames) / b.fps;
            h.drum     = d;
            h.velocity = juce::jlimit (30, 127, (int) std::lround (122.0f + rel * 3.0f));
            hits.push_back (h);
        };

        for (auto& o : onsets)
        {
            const float midOverLow = o.added[Mid] - o.added[Low];
            const bool snareShaped = midOverLow > kickMidLow + 8.0f;

            bool snare = o.rise[Mid] >= minRise && o.rel[Mid] >= snareQuiet;
            bool kick  = o.rise[Low] >= minRise && o.rel[Low] >= kickQuiet;
            if (kick && snare)
            {
                if (! snareShaped)              snare = false;   // the kick's click, not a snare
                else if (o.rel[Low] < -6.0f)    kick = false;    // the snare's body in the low band
            }
            else if (snare && ! snareShaped && o.rel[Low] > -12.0f)
                snare = false;                                    // kick whose low end was already ringing

            bool hat = o.rise[High] >= minRise && o.rel[High] >= hatQuiet;
            if (hat && snare)   // a snare's rattle reaches the hat band too: only call it a hat as well if the
                                // high end stands out the way plain hats do in this recording
                hat = ! hatShape.empty() && (o.added[High] - o.added[Mid]) > hatHighMid - 12.0f && o.rel[High] > -8.0f;

            if (kick)  add (o, Kick, o.rel[Low]);
            if (snare) add (o, Snare, o.rel[Mid]);
            if (hat)
            {
                // Open hat: the high band rings on (stays within 10 dB of its peak for 120 ms+).
                const auto& hdb = b.db[High];
                const float peak = o.level[High];
                int ring = 0;
                for (int f = o.frame + 2; f < frames && hdb[(size_t) f] > peak - 10.0f; ++f) ++ring;
                add (o, ring / b.fps > 0.12 ? OpenHat : ClosedHat, o.rel[High]);
            }
        }

        // 4. Tempo and where beat 1 is.
        res.bpmDetected = s.bpm <= 0.0;
        res.bpm = res.bpmDetected ? estimateTempo (odf, b.fps, duration, s.tempoHint) : s.bpm;
        const double beatSec = 60.0 / res.bpm;
        double first = hits.empty() ? 0.0 : hits.front().seconds;
        for (auto& h : hits) first = std::min (first, h.seconds);
        res.startSeconds = (! s.beatOneAtFirstHit || first < 0.02 || first > beatSec * 0.75) ? 0.0 : first;

        const double totalBeats = (duration - res.startSeconds) / beatSec;
        const double barsExact = totalBeats / 4.0;
        res.bars = juce::jmax (1, std::abs (barsExact - std::round (barsExact)) < 0.15 ? (int) std::lround (barsExact)
                                                                                        : (int) std::ceil (barsExact));
        const double loopBeats = res.bars * 4.0;

        // 5. Beats, snapped to 16ths, one hit per drum per step.
        std::vector<Hit> out;
        for (auto h : hits)
        {
            h.beat = (h.seconds - res.startSeconds) / beatSec;
            if (s.quantise) h.beat = std::round (h.beat * 4.0) / 4.0;
            if (h.beat < -0.13 || h.beat >= loopBeats - (s.quantise ? 1.0e-6 : 0.0)) continue;
            h.beat = std::max (0.0, h.beat);
            const bool dup = std::any_of (out.begin(), out.end(), [&] (const Hit& o)
            {
                const bool sameFamily = o.drum == h.drum || ((o.drum == ClosedHat || o.drum == OpenHat) && (h.drum == ClosedHat || h.drum == OpenHat));
                return sameFamily && std::abs (o.beat - h.beat) < (s.quantise ? 1.0e-6 : 0.06);
            });
            if (! dup) out.push_back (h);
        }
        std::sort (out.begin(), out.end(), [] (const Hit& a, const Hit& c) { return a.beat < c.beat; });
        res.hits = std::move (out);
        for (auto& h : res.hits) ++res.counts[(size_t) h.drum];
        return res;
    }

    Pattern AudioToMidi::Result::toPattern() const
    {
        Pattern p;
        p.lengthBeats = bars * 4.0;
        p.channel = 10;
        p.sourceBpm = bpm;
        for (auto& h : hits)
        {
            const int note = gmNoteFor (h.drum);
            p.events.push_back ({ h.beat, true, note, h.velocity });
            p.events.push_back ({ std::fmod (h.beat + 0.125, p.lengthBeats), false, note, 0 });
        }
        p.sortEvents();
        return p;
    }

    juce::MidiFile AudioToMidi::Result::toMidiFile() const
    {
        constexpr int tpq = 960;
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm)), 0.0);
        seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
        for (auto& h : hits)
        {
            const int note = gmNoteFor (h.drum);
            seq.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) h.velocity), h.beat * tpq);
            seq.addEvent (juce::MidiMessage::noteOff (10, note), (h.beat + 0.125) * tpq);
        }
        // End-of-loop marker so the clip is a whole number of bars long.
        seq.addEvent (juce::MidiMessage::endOfTrack(), bars * 4.0 * tpq);
        seq.sort();
        seq.updateMatchedPairs();
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (tpq);
        mf.addTrack (seq);
        return mf;
    }

    juce::String AudioToMidi::Result::summary() const
    {
        juce::StringArray parts;
        for (int d = 0; d < numDrums; ++d)
            if (counts[(size_t) d] > 0)
                parts.add (juce::String (counts[(size_t) d]) + " " + drumName ((Drum) d));
        return juce::String (bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM"
             + (bpmDetected ? " (detected)" : "") + ", " + juce::String (bars) + (bars == 1 ? " bar: " : " bars: ")
             + (parts.isEmpty() ? juce::String ("no hits found") : parts.joinIntoString (", "));
    }
}
