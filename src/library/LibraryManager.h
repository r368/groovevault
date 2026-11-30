#pragma once

#include "LibraryDB.h"
#include "../engine/Pattern.h"
#include <atomic>
#include <memory>

namespace gv
{
    // Owns the library database and the in-memory item list.
    // First run: a background thread unpacks the bundled pack and indexes it.
    // After that everything here is message-thread only.
    class LibraryManager : private juce::Thread
    {
    public:
        enum class State { NotStarted, Indexing, Ready, Failed };

        LibraryManager();
        ~LibraryManager() override;

        void start();                       // message thread; returns immediately

        // Polled from a timer: returns true once, when the background work has finished.
        bool collectIfReady();

        State getState() const noexcept     { return state.load(); }
        float getProgress() const noexcept  { return progress.load(); }

        const std::vector<LibraryItem>& getItems() const noexcept { return items; }
        const LibraryItem* findItem (juce::int64 id) const;

        void setFavourite (juce::int64 id, bool fav);

        // Adds an item (e.g. a converted clip) to the DB and the in-memory list. Returns its id, 0 on failure.
        juce::int64 addItem (LibraryItem item);
        int addItems (std::vector<LibraryItem> newItems);   // one transaction; returns how many were added
        void notePlayed (juce::int64 id);

        // Reads the item's MIDI file and builds a loop. Message thread.
        static std::unique_ptr<Pattern> loadPattern (const LibraryItem& item);

        static juce::File getRootDir();     // %APPDATA%/Red Media/GrooveVault/<Drums|Melodic>

    private:
        void run() override;

        LibraryDB db;
        std::vector<LibraryItem> items, pendingItems;
        juce::CriticalSection pendingLock;
        std::atomic<State> state { State::NotStarted };
        std::atomic<float> progress { 0.0f };
        std::atomic<bool>  pendingReady { false };
    };
}
