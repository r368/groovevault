#pragma once

#include "Theory.h"
#include <cstdint>

namespace hm
{
    struct HistoryEntry
    {
        Chord chord;
        double startBeat = 0.0;       // host song position (quarter notes), if the transport was running
        double lengthBeats = 0.0;     // filled in when the next chord arrives (live for the newest)
        std::int64_t startMs = 0;
        bool fromTransport = false;
    };

    // Follows the detected chord over time: debounces it, keeps a history of changes,
    // and accumulates which pitch classes have been heard (for the song key guess).
    class ChordTracker
    {
    public:
        int minStableMs = 120;      // a chord must hold this long to count as a change
        size_t maxEntries = 64;

        // Call ~30x a second with the latest detection.
        void update (const Detection& d, std::int64_t nowMs, double ppq, bool playing, double bpm);

        const std::vector<HistoryEntry>& history() const noexcept { return entries; }
        std::vector<HistoryEntry>& history() noexcept { return entries; }
        const Chord& current() const noexcept { return stable; }
        const std::array<double, 12>& keyWeights() const noexcept { return weights; }
        int version() const noexcept { return changeCount; }

        // Length of an entry; the newest one is still growing.
        double lengthOf (size_t index, std::int64_t nowMs, double ppq, bool playing, double bpm) const;

        void clear();
        void restore (std::vector<HistoryEntry> e) { entries = std::move (e); ++changeCount; }

    private:
        std::vector<HistoryEntry> entries;
        Chord stable, candidate;
        std::int64_t candidateSince = 0, lastUpdate = 0;
        std::array<double, 12> weights {};
        int changeCount = 0;
    };
}
