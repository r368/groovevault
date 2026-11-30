#pragma once

#include "LibraryItem.h"
#include <vector>

struct sqlite3;

namespace gv
{
    // Thin SQLite wrapper. Message/background threads only - never the audio thread.
    class LibraryDB
    {
    public:
        LibraryDB() = default;
        ~LibraryDB();

        bool open (const juce::File& dbFile);
        void close();
        bool isOpen() const noexcept { return db != nullptr; }

        bool exec (const char* sql);
        void begin()  { exec ("BEGIN"); }
        void commit() { exec ("COMMIT"); }

        int countItemsFromSource (const juce::String& source);
        juce::int64 insertItem (const LibraryItem& item);
        std::vector<LibraryItem> loadAllItems();

        void setFavourite (juce::int64 itemId, bool fav);
        void notePlayed (juce::int64 itemId);   // play count + last played (history arrives in Phase 2)

        juce::String getMeta (const juce::String& key);
        void setMeta (const juce::String& key, const juce::String& value);

    private:
        sqlite3* db = nullptr;
        JUCE_DECLARE_NON_COPYABLE (LibraryDB)
    };
}
