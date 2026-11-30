#pragma once

#include "LibraryManager.h"
#include "../engine/DrumMap.h"

namespace gv
{
    // Brings your own MIDI beats into the library. Each file is copied into
    // <library>/My MIDI/<category>/ in GrooveVault's own drum notes, so it plays, searches,
    // converts and exports like every bundled groove. The category is the sub-folder it came
    // from (or the folder you picked), and it becomes the groove's style for sorting.
    struct UserImport
    {
        struct Report
        {
            int files = 0, items = 0;
            juce::StringArray failed;   // file names that had no usable notes
            juce::String summary() const;
        };

        // sourceMap: the drum map the files were written for (nullptr = General MIDI). Drums plugin only.
        static Report importFiles (LibraryManager& lib, const juce::Array<juce::File>& files,
                                   const juce::File& baseFolder, const DrumMap* sourceMap);

        // All .mid/.midi files under a folder, sub-folders included.
        static juce::Array<juce::File> findMidiFiles (const juce::File& folder);

        static double tempoOf (const juce::MidiFile& mf, const juce::String& fileName);   // file tempo, else "120bpm" in the name, else 120
        static constexpr const char* source = "My MIDI";
    };
}
