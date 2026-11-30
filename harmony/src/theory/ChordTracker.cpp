#include "ChordTracker.h"
#include <algorithm>

namespace hm
{
    void ChordTracker::update (const Detection& d, std::int64_t now, double ppq, bool playing, double bpm)
    {
        const double dt = lastUpdate > 0 ? std::clamp ((double) (now - lastUpdate) / 1000.0, 0.0, 0.25) : 0.0;
        lastUpdate = now;

        for (int pc = 0; pc < 12; ++pc)
        {
            weights[(size_t) pc] *= 0.9995;   // slowly forget (half-life a few minutes of playing)
            if (d.heard & (1u << pc)) weights[(size_t) pc] += dt;
        }

        // Single notes (a bass line, a melody) show live but don't make a history entry.
        if (! d.chord.valid || d.singleNote)
            return;

        if (! (d.chord == candidate))
        {
            candidate = d.chord;
            candidateSince = now;
            return;
        }
        if (now - candidateSince < minStableMs || candidate == stable)
            return;

        stable = candidate;
        if (! entries.empty())
            entries.back().lengthBeats = lengthOf (entries.size() - 1, now, ppq, playing, bpm);

        HistoryEntry e;
        e.chord = stable;
        e.startMs = candidateSince;
        e.fromTransport = playing;
        // Back-date the start to when the chord first appeared.
        e.startBeat = ppq - (double) (now - candidateSince) / 60000.0 * bpm;
        entries.push_back (e);
        if (entries.size() > maxEntries)
            entries.erase (entries.begin(), entries.begin() + (long) (entries.size() - maxEntries));
        ++changeCount;
    }

    double ChordTracker::lengthOf (size_t i, std::int64_t now, double ppq, bool playing, double bpm) const
    {
        if (i >= entries.size()) return 0.0;
        const auto& e = entries[i];
        if (i + 1 < entries.size() && e.lengthBeats > 0.0)
            return e.lengthBeats;
        if (e.fromTransport && playing && ppq > e.startBeat)
            return ppq - e.startBeat;
        return std::max (0.0, (double) (now - e.startMs) / 60000.0 * bpm);
    }

    void ChordTracker::clear()
    {
        entries.clear();
        stable = {};
        candidate = {};
        weights.fill (0.0);
        ++changeCount;
    }
}
