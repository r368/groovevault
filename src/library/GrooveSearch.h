#pragma once

#include "LibraryItem.h"
#include "../engine/Pattern.h"
#include <array>
#include <atomic>
#include <memory>
#include <thread>
#include <unordered_map>
#include <vector>

namespace gv
{
    // Rows of the search grid. Several drums fold into one row (rimshot and clap count as
    // snare, all toms are "Toms", every cymbal crash is "Crash").
    enum class SearchLane { Kick, Snare, HiHat, OpenHat, Ride, Crash, Toms, count };
    constexpr int numSearchLanes = (int) SearchLane::count;

    juce::String searchLaneName (int lane);
    int searchLaneForInternalNote (int note);    // -1 = not searched (cowbell, pedal hat...)
    int internalNoteForSearchLane (int lane);    // for auditioning a row

    // What the user put on the grid: 16th-note steps, 4/4, one or two bars.
    struct GrooveQuery
    {
        int bars = 1;
        std::array<std::uint32_t, (size_t) numSearchLanes> steps {};   // bit i = 16th step i

        int  numSteps() const noexcept               { return bars * 16; }
        bool get (int lane, int step) const noexcept { return (steps[(size_t) lane] >> step) & 1u; }
        void set (int lane, int step, bool on) noexcept
        {
            const auto bit = 1u << step;
            steps[(size_t) lane] = on ? (steps[(size_t) lane] | bit) : (steps[(size_t) lane] & ~bit);
        }
        bool isEmpty() const noexcept;
        int  numHits() const noexcept;

        // Quantises a drum pattern (internal notes) onto the grid. Uses its first `bars` bars.
        static GrooveQuery fromPattern (const Pattern& p, int bars);

        juce::String toString() const;              // for saving with the project
        static GrooveQuery fromString (const juce::String& s);
    };

    struct SearchResult
    {
        const LibraryItem* item = nullptr;
        float score = 0.0f;          // 0..1, rhythm match (with a small tempo tie-break)
        Feel  feel  = Feel::Normal;  // how the groove has to be played to match
    };

    // Finds grooves whose kick/snare/hats line up with a query, also trying each groove
    // at half time and double time. Onsets are read once per MIDI file (on a background
    // thread for the bundled library) and kept in memory: about 2 MB for the whole GMD.
    class GrooveSearch
    {
    public:
        GrooveSearch() = default;
        ~GrooveSearch();

        // Message thread. Reads every file in `paths` on a background thread.
        void startIndexing (std::vector<juce::String> paths);
        // Message thread. Takes the background result once it's done. True when it changed.
        bool collectIfReady();
        bool isIndexing() const noexcept  { return worker != nullptr; }
        bool hasIndex() const noexcept    { return ! files.empty(); }
        float getProgress() const noexcept { return progress.load(); }

        // Message thread. Items whose file isn't indexed yet are read on the spot.
        std::vector<SearchResult> search (const GrooveQuery& query,
                                          const std::vector<const LibraryItem*>& candidates,
                                          bool tryHalfAndDouble, double hostBpm,
                                          int maxResults = 60, int maxPerFile = 2);

        struct Onset { float beat; std::uint8_t velocity; };
        struct FileOnsets
        {
            std::array<std::vector<Onset>, (size_t) numSearchLanes> lanes;   // sorted by beat
        };
        static std::shared_ptr<FileOnsets> readFile (const juce::String& path);

        // Score of one region of onsets against the query (exposed for tests).
        static float scoreRegion (const GrooveQuery& q, const FileOnsets& f,
                                  double startBeat, double lengthBeats, Feel feel);

    private:
        using Map = std::unordered_map<juce::String, std::shared_ptr<FileOnsets>>;
        const FileOnsets* find (const juce::String& path);

        Map files;
        std::unique_ptr<std::thread> worker;
        std::unique_ptr<Map> pending;
        std::atomic<bool> done { false }, cancel { false };
        std::atomic<float> progress { 0.0f };
    };
}
