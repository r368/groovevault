#pragma once

#include "../engine/DrumMap.h"
#include <vector>

namespace gv
{
    // Built-in maps plus the user's maps in %APPDATA%/Red Media/GrooveVault/DrumMaps/*.gvmap.
    // Message thread only.
    class DrumMapLibrary
    {
    public:
        DrumMapLibrary() { reload(); }

        void reload();
        const std::vector<DrumMap>& getMaps() const noexcept { return maps; }
        const DrumMap* find (const juce::String& name) const;
        bool isBuiltIn (const juce::String& name) const;

        // Imports any supported map file and saves it as a .gvmap. Returns the map's name, or empty + error.
        juce::String importFile (const juce::File& file, juce::String& message);
        bool save (const DrumMap& map);          // writes/overwrites <name>.gvmap
        bool remove (const juce::String& name);  // user maps only

        static juce::File getFolder();
        static juce::File fileFor (const juce::String& mapName);

    private:
        std::vector<DrumMap> maps;
        int numBuiltIn = 0;
    };
}
