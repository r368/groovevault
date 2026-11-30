#include "GrooveSearch.h"
#include "../engine/DrumMap.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace gv
{
    // ------------------------------------------------------------------ lanes
    juce::String searchLaneName (int lane)
    {
        static const char* names[] = { "Kick", "Snare", "Hi-hat", "Open hat", "Ride", "Crash", "Toms" };
        return juce::isPositiveAndBelow (lane, numSearchLanes) ? names[lane] : "";
    }

    int searchLaneForInternalNote (int note)
    {
        Lane l;
        if (! laneForInternalNote (note, l))
            return -1;

        switch (l)
        {
            case Lane::Kick:                                   return (int) SearchLane::Kick;
            case Lane::Snare: case Lane::SnareRim:
            case Lane::SideStick: case Lane::Clap:             return (int) SearchLane::Snare;
            case Lane::HatClosed: case Lane::HatHalf:          return (int) SearchLane::HiHat;
            case Lane::HatOpen:                                return (int) SearchLane::OpenHat;
            case Lane::Ride: case Lane::RideBell:              return (int) SearchLane::Ride;
            case Lane::Crash1: case Lane::Crash2:
            case Lane::China: case Lane::Splash:               return (int) SearchLane::Crash;
            case Lane::Tom1: case Lane::Tom2:
            case Lane::Tom3: case Lane::Tom4:                  return (int) SearchLane::Toms;
            case Lane::HatPedal: case Lane::Cowbell:
            case Lane::Tambourine: case Lane::numLanes:        break;
        }
        return -1;
    }

    int internalNoteForSearchLane (int lane)
    {
        static const Lane lanes[] = { Lane::Kick, Lane::Snare, Lane::HatClosed, Lane::HatOpen,
                                      Lane::Ride, Lane::Crash1, Lane::Tom2 };
        return juce::isPositiveAndBelow (lane, numSearchLanes) ? internalNoteForLane (lanes[lane]) : 36;
    }

    // ------------------------------------------------------------------ query
    bool GrooveQuery::isEmpty() const noexcept
    {
        return numHits() == 0;
    }

    int GrooveQuery::numHits() const noexcept
    {
        const auto mask = bars >= 2 ? 0xffffffffu : 0xffffu;
        int n = 0;
        for (auto s : steps)
            for (auto v = s & mask; v != 0; v &= v - 1)
                ++n;
        return n;
    }

    GrooveQuery GrooveQuery::fromPattern (const Pattern& p, int bars)
    {
        GrooveQuery q;
        q.bars = juce::jlimit (1, 2, bars);
        const int n = q.numSteps();
        for (auto& e : p.events)
        {
            if (! e.isNoteOn) continue;
            const int lane = searchLaneForInternalNote (e.note);
            if (lane < 0) continue;
            int step = (int) std::lround (e.beat / 0.25);
            if (step == n && e.beat < n * 0.25 + 0.125) step = 0;   // a hit pushed just before the loop point
            if (juce::isPositiveAndBelow (step, n))
                q.set (lane, step, true);
        }
        return q;
    }

    juce::String GrooveQuery::toString() const
    {
        juce::StringArray parts;
        parts.add (juce::String (bars));
        for (auto s : steps)
            parts.add (juce::String::toHexString ((juce::int64) s));
        return parts.joinIntoString (":");
    }

    GrooveQuery GrooveQuery::fromString (const juce::String& text)
    {
        GrooveQuery q;
        juce::StringArray parts;
        parts.addTokens (text, ":", "");
        if (parts.size() != numSearchLanes + 1)
            return q;
        q.bars = juce::jlimit (1, 2, parts[0].getIntValue());
        for (int i = 0; i < numSearchLanes; ++i)
            q.steps[(size_t) i] = (std::uint32_t) parts[i + 1].getHexValue64();
        return q;
    }

    // ------------------------------------------------------------------ index
    GrooveSearch::~GrooveSearch()
    {
        cancel.store (true);
        if (worker != nullptr && worker->joinable())
            worker->join();
    }

    std::shared_ptr<GrooveSearch::FileOnsets> GrooveSearch::readFile (const juce::String& path)
    {
        juce::FileInputStream in ((juce::File (path)));
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in))
            return nullptr;

        const auto len = std::max (1.0, midiFileLengthBeats (mf) + 1.0);
        const auto p = patternFromMidiFile (mf, 0.0, len, true);   // drum notes normalised to GM

        auto f = std::make_shared<FileOnsets>();
        for (auto& e : p.events)
        {
            if (! e.isNoteOn) continue;
            const int lane = searchLaneForInternalNote (e.note);
            if (lane >= 0)
                f->lanes[(size_t) lane].push_back ({ (float) e.beat, (std::uint8_t) juce::jlimit (1, 127, e.velocity) });
        }
        for (auto& l : f->lanes)
            std::sort (l.begin(), l.end(), [] (const Onset& a, const Onset& b) { return a.beat < b.beat; });
        return f;
    }

    void GrooveSearch::startIndexing (std::vector<juce::String> paths)
    {
        if (worker != nullptr)
            return;

        done.store (false);
        cancel.store (false);
        progress.store (0.0f);
        worker = std::make_unique<std::thread> ([this, paths = std::move (paths)]
        {
            auto result = std::make_unique<Map>();
            for (size_t i = 0; i < paths.size() && ! cancel.load(); ++i)
            {
                if (result->find (paths[i]) == result->end())
                    if (auto f = readFile (paths[i]))
                        (*result)[paths[i]] = std::move (f);
                progress.store ((float) (i + 1) / (float) std::max<size_t> (1, paths.size()));
            }
            pending = std::move (result);
            done.store (true);
        });
    }

    bool GrooveSearch::collectIfReady()
    {
        if (worker == nullptr || ! done.load())
            return false;

        worker->join();
        worker.reset();
        if (pending != nullptr)
        {
            for (auto& kv : *pending)
                files[kv.first] = kv.second;
            pending.reset();
        }
        return true;
    }

    const GrooveSearch::FileOnsets* GrooveSearch::find (const juce::String& path)
    {
        if (auto it = files.find (path); it != files.end())
            return it->second.get();

        if (isIndexing())
            return nullptr;   // the background read will bring it

        auto f = readFile (path);   // e.g. a clip saved from the converter after indexing
        auto* raw = f.get();
        files[path] = std::move (f);
        return raw;
    }

    // ------------------------------------------------------------------ scoring
    namespace
    {
        constexpr double tolerance   = 0.12;   // quarter notes, in grid time (just under half a 16th)
        constexpr int    accentVel   = 45;     // softer hits (ghost notes) never count against a match
        constexpr float  laneWeight[] = { 1.0f, 1.0f, 0.5f, 0.4f, 0.4f, 0.3f, 0.4f };

        // Onsets of one lane inside the looped region [S, S+L), mapped to grid time for the window
        // starting at groove beat w. Hits up to `tolerance` early still count for the first step.
        void gather (const std::vector<GrooveSearch::Onset>& lane, double S, double L, double w,
                     double windowG, double scale, std::vector<std::pair<double, int>>& out)
        {
            out.clear();
            const auto first = std::lower_bound (lane.begin(), lane.end(), (float) (S - 1.0e-4),
                                                 [] (const GrooveSearch::Onset& o, float b) { return o.beat < b; });
            const double early = tolerance / scale;
            const double from = w - early, to = w + windowG - early;

            // The region repeats, so walk it as many times as the window needs.
            const int firstRep = (int) std::floor ((from - S) / L);
            const int lastRep  = (int) std::floor ((to - S) / L);
            for (int k = firstRep; k <= lastRep; ++k)
            {
                for (auto it = first; it != lane.end() && it->beat < S + L - 1.0e-4; ++it)
                {
                    const double t = it->beat + k * L;
                    if (t >= from && t < to)
                        out.push_back ({ (t - w) * scale, it->velocity });
                }
            }
            std::sort (out.begin(), out.end());
        }

        float scoreWindow (const GrooveQuery& q, const GrooveSearch::FileOnsets& f,
                           double S, double L, double w, double windowG, double scale)
        {
            std::vector<std::pair<double, int>> g;
            g.reserve (64);
            std::vector<double> qp;
            qp.reserve (32);

            float sum = 0.0f, total = 0.0f;
            for (int lane = 0; lane < numSearchLanes; ++lane)
            {
                qp.clear();
                for (int s = 0; s < q.numSteps(); ++s)
                    if (q.get (lane, s))
                        qp.push_back (s * 0.25);
                if (qp.empty())
                    continue;   // rows left empty don't matter

                gather (f.lanes[(size_t) lane], S, L, w, windowG, scale, g);

                // Each wanted step is matched by the nearest unused hit within tolerance.
                std::vector<bool> used (g.size(), false);
                int matched = 0;
                for (double x : qp)
                {
                    int best = -1;
                    double bestD = tolerance;
                    for (size_t i = 0; i < g.size(); ++i)
                    {
                        const double d = std::abs (g[i].first - x);
                        if (! used[i] && d <= bestD) { bestD = d; best = (int) i; }
                    }
                    if (best >= 0) { used[(size_t) best] = true; ++matched; }
                }

                // Loud hits where the grid has nothing count against it (flams count once).
                int extras = 0;
                double lastExtra = -10.0;
                for (size_t i = 0; i < g.size(); ++i)
                {
                    if (used[i] || g[i].second < accentVel) continue;
                    bool nearWanted = false;
                    for (double x : qp)
                        if (std::abs (g[i].first - x) <= tolerance) { nearWanted = true; break; }
                    if (nearWanted || g[i].first - lastExtra < 0.08) continue;
                    lastExtra = g[i].first;
                    ++extras;
                }

                const float laneScore = (2.0f * (float) matched) / (float) (qp.size() + (size_t) matched + (size_t) extras);
                sum   += laneWeight[lane] * laneScore;
                total += laneWeight[lane];
            }
            return total > 0.0f ? sum / total : 0.0f;
        }
    }

    float GrooveSearch::scoreRegion (const GrooveQuery& q, const FileOnsets& f,
                                     double startBeat, double lengthBeats, Feel feel)
    {
        if (q.isEmpty() || lengthBeats <= 0.0)
            return 0.0f;

        const double scale   = feelScale (feel);
        const double windowG = q.bars * 4.0 / scale;          // groove beats covered by the grid
        const double stepG   = std::min (4.0, windowG);       // try every bar (or half bar at half time)

        float best = 0.0f;
        for (double w = startBeat; w < startBeat + lengthBeats - 1.0e-6; w += stepG)
            best = std::max (best, scoreWindow (q, f, startBeat, lengthBeats, w, windowG, scale));
        return best;
    }

    std::vector<SearchResult> GrooveSearch::search (const GrooveQuery& query,
                                                    const std::vector<const LibraryItem*>& candidates,
                                                    bool tryHalfAndDouble, double hostBpm,
                                                    int maxResults, int maxPerFile)
    {
        std::vector<SearchResult> all;
        if (query.isEmpty())
            return all;

        for (const auto* it : candidates)
        {
            // Loops only (whole performances are reachable through their slices), 4/4 like the grid.
            if (it == nullptr || it->timeSigNum != 4 || it->timeSigDen != 4 || it->bars > 8.0)
                continue;
            const auto* f = find (it->path);
            if (f == nullptr)
                continue;

            SearchResult r { it, 0.0f, Feel::Normal };
            for (auto feel : { Feel::Normal, Feel::Half, Feel::Double })
            {
                if (feel != Feel::Normal && ! tryHalfAndDouble)
                    break;
                float s = scoreRegion (query, *f, it->startBeat, it->lengthBeats, feel);
                if (s <= 0.0f)
                    continue;

                // Small tie-break: grooves whose natural tempo suits the host tempo at this feel.
                const double natural = hostBpm / feelScale (feel);
                const float tempoFit = (float) std::max (0.0, 1.0 - std::abs (natural - it->bpm) / 60.0);
                s = s * 0.94f + 0.06f * tempoFit * s;
                if (feel != Feel::Normal) s *= 0.97f;   // the straight reading wins a tie

                if (s > r.score) { r.score = s; r.feel = feel; }
            }
            if (r.score >= 0.35f)
                all.push_back (r);
        }

        std::stable_sort (all.begin(), all.end(), [] (const SearchResult& a, const SearchResult& b)
        {
            if (std::abs (a.score - b.score) > 1.0e-6f) return a.score > b.score;
            return a.item->bars < b.item->bars;   // shorter loop first
        });

        std::vector<SearchResult> out;
        std::map<juce::String, int> perFile;
        for (auto& r : all)
        {
            if ((int) out.size() >= maxResults) break;
            if (++perFile[r.item->path] > maxPerFile) continue;
            out.push_back (r);
        }
        return out;
    }
}
