#pragma once

#include "LibraryItem.h"
#include <vector>

namespace gv
{
    struct Recommender
    {
        // Tempo distance, counting half-time and double-time as a fit:
        // min(|bpm - host|, |2*bpm - host|, |bpm/2 - host|).
        static double tempoDistance (double itemBpm, double hostBpm) noexcept;

        // Lower is better. Style match takes a bonus off the distance.
        static double score (const LibraryItem& item, double hostBpm, const juce::String& preferredStyle) noexcept;

        static constexpr double styleBonus = 4.0;

        // Returns indices into `items` (already filtered by the caller), best first, at most maxResults.
        // maxPerFile keeps one long performance (and its loop slices) from filling the whole list.
        static std::vector<int> rank (const std::vector<const LibraryItem*>& items, double hostBpm,
                                      const juce::String& preferredStyle, int maxResults = 50, int maxPerFile = 2);
    };
}
