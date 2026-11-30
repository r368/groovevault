#include "DrumMapLibrary.h"
#include "LibraryManager.h"

namespace gv
{
    juce::File DrumMapLibrary::getFolder()
    {
        return LibraryManager::getRootDir().getParentDirectory().getChildFile ("DrumMaps");
    }

    juce::File DrumMapLibrary::fileFor (const juce::String& mapName)
    {
        return getFolder().getChildFile (juce::File::createLegalFileName (mapName) + ".gvmap");
    }

    void DrumMapLibrary::reload()
    {
        maps.clear();
        maps.push_back (DrumMap::generalMidi());
        maps.push_back (DrumMap::abletonDrumRack());
        numBuiltIn = (int) maps.size();

        auto files = getFolder().findChildFiles (juce::File::findFiles, false, "*.gvmap");
        files.sort();
        for (auto& f : files)
        {
            DrumMap m;
            juce::String err;
            if (loadDrumMapFile (f, m, err) && find (m.name) == nullptr)
            {
                m.origin = "Custom";
                maps.push_back (std::move (m));
            }
        }
    }

    const DrumMap* DrumMapLibrary::find (const juce::String& name) const
    {
        for (auto& m : maps)
            if (m.name == name)
                return &m;
        return nullptr;
    }

    bool DrumMapLibrary::isBuiltIn (const juce::String& name) const
    {
        for (int i = 0; i < numBuiltIn; ++i)
            if (maps[(size_t) i].name == name)
                return true;
        return false;
    }

    juce::String DrumMapLibrary::importFile (const juce::File& file, juce::String& message)
    {
        DrumMap m;
        if (! loadDrumMapFile (file, m, message))
            return {};

        if (m.name.isEmpty())
            m.name = file.getFileNameWithoutExtension();

        // Don't overwrite a built-in; give a clashing import a new name.
        if (isBuiltIn (m.name))
            m.name << " (imported)";

        if (! save (m))
        {
            message = "Couldn't save the map to " + getFolder().getFullPathName();
            return {};
        }
        reload();
        return m.name;
    }

    bool DrumMapLibrary::save (const DrumMap& map)
    {
        if (map.name.trim().isEmpty() || isBuiltIn (map.name))
            return false;
        const bool ok = saveDrumMapFile (map, fileFor (map.name));
        reload();
        return ok;
    }

    bool DrumMapLibrary::remove (const juce::String& name)
    {
        if (isBuiltIn (name)) return false;
        const bool ok = fileFor (name).deleteFile();
        reload();
        return ok;
    }
}
