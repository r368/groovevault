#include "Recommender.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace gv
{
    double Recommender::tempoDistance (double b, double h) noexcept
    {
        return std::min ({ std::abs (b - h), std::abs (b * 2.0 - h), std::abs (b * 0.5 - h) });
    }

    double Recommender::score (const LibraryItem& item, double hostBpm, const juce::String& preferredStyle) noexcept
    {
        double s = tempoDistance (item.bpm, hostBpm);
        if (preferredStyle.isNotEmpty() && item.style.equalsIgnoreCase (preferredStyle))
            s -= styleBonus;
        return s;
    }

    std::vector<int> Recommender::rank (const std::vector<const LibraryItem*>& items, double hostBpm,
                                        const juce::String& preferredStyle, int maxResults, int maxPerFile)
    {
        std::vector<int> idx ((size_t) items.size());
        std::iota (idx.begin(), idx.end(), 0);

        std::vector<double> scores (items.size());
        for (size_t i = 0; i < items.size(); ++i)
            scores[i] = score (*items[i], hostBpm, preferredStyle);

        std::sort (idx.begin(), idx.end(), [&] (int a, int b)
        {
            if (scores[(size_t) a] < scores[(size_t) b]) return true;
            if (scores[(size_t) b] < scores[(size_t) a]) return false;
            return items[(size_t) a]->id < items[(size_t) b]->id;   // stable tie-break
        });
        std::vector<int> out;
        std::map<juce::String, int> perFile;
        for (int i : idx)
        {
            if ((int) out.size() >= maxResults)
                break;
            if (maxPerFile > 0 && items[(size_t) i]->path.isNotEmpty()
                && ++perFile[items[(size_t) i]->path] > maxPerFile)
                continue;
            out.push_back (i);
        }
        return out;
    }
}
