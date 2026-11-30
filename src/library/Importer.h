#pragma once

#include "LibraryDB.h"
#include <functional>

namespace gv
{
    namespace sources
    {
        inline const juce::String gmd      = "Groove MIDI Dataset";
        inline const juce::String melodic  = "GrooveVault Melodic Pack";
    }

    struct Importer
    {
        enum class Pack { GrooveMidiDataset, MelodicStarter };

        using Progress = std::function<void (float)>;

        // Unzips a bundled pack into libraryRoot and indexes it into the DB.
        // Background thread. Returns the number of items added.
        static int installBundledPack (LibraryDB& db, const void* zipData, size_t zipSize,
                                       const juce::File& libraryRoot, Pack pack, const Progress& progress);

        // Exposed for tests.
        static juce::StringArray parseCsvLine (const juce::String& line);
        static void parseTimeSig (const juce::String& text, int& num, int& den);
    };
}
