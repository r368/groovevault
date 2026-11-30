#include "LibraryManager.h"
#include "Importer.h"
#include "GVData.h"

#ifndef GV_MELODIC
 #define GV_MELODIC 0
#endif

namespace gv
{
    namespace
    {
        constexpr const char* flavour = GV_MELODIC ? "Melodic" : "Drums";

        // Bump when the bundled pack or the indexing rules change; forces a re-index.
        constexpr const char* libraryVersion = "1";

        const char* findBundledZip (int& size)
        {
            for (int i = 0; i < GVData::namedResourceListSize; ++i)
            {
                const juce::String original = GVData::getNamedResourceOriginalFilename (GVData::namedResourceList[i]);
                if (original.endsWithIgnoreCase (".zip"))
                    return GVData::getNamedResource (GVData::namedResourceList[i], size);
            }
            size = 0;
            return nullptr;
        }
    }

    LibraryManager::LibraryManager() : juce::Thread ("GrooveVault library") {}

    LibraryManager::~LibraryManager()
    {
        stopThread (10000);
    }

    juce::File LibraryManager::getRootDir()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Red Media").getChildFile ("GrooveVault").getChildFile (flavour);
    }

    void LibraryManager::start()
    {
        if (state.load() != State::NotStarted)
            return;
        state.store (State::Indexing);
        startThread (juce::Thread::Priority::low);
    }

    void LibraryManager::run()
    {
        const auto root = getRootDir();
        root.createDirectory();

        // Several plugin instances may start at once; only one indexes.
        juce::InterProcessLock lock (juce::String ("RedMediaGrooveVault") + flavour);
        while (! lock.enter (200))
            if (threadShouldExit())
                return;

        if (! db.open (root.getChildFile ("library.db")))
        {
            state.store (State::Failed);
            return;
        }

        const auto packSource = GV_MELODIC ? sources::melodic : sources::gmd;

        if (db.getMeta ("bundled_version") != libraryVersion || db.countItemsFromSource (packSource) == 0)
        {
            db.exec (("DELETE FROM items WHERE source = '" + packSource + "'").toRawUTF8());

            int size = 0;
            if (auto* zip = findBundledZip (size))
            {
                Importer::installBundledPack (db, zip, (size_t) size, root.getChildFile ("Packs"),
                                              GV_MELODIC ? Importer::Pack::MelodicStarter : Importer::Pack::GrooveMidiDataset,
                                              [this] (float p) { progress.store (p); });
                db.setMeta ("bundled_version", libraryVersion);
            }
        }

        auto loaded = db.loadAllItems();
        {
            const juce::ScopedLock sl (pendingLock);
            pendingItems = std::move (loaded);
        }
        progress.store (1.0f);
        pendingReady.store (true);
    }

    bool LibraryManager::collectIfReady()
    {
        if (! pendingReady.exchange (false))
            return false;

        stopThread (2000);   // finished already; this just joins it
        {
            const juce::ScopedLock sl (pendingLock);
            items = std::move (pendingItems);
        }
        state.store (State::Ready);
        return true;
    }

    const LibraryItem* LibraryManager::findItem (juce::int64 id) const
    {
        for (auto& it : items)
            if (it.id == id)
                return &it;
        return nullptr;
    }

    void LibraryManager::setFavourite (juce::int64 id, bool fav)
    {
        if (state.load() != State::Ready) return;
        for (auto& it : items)
            if (it.id == id) it.favourite = fav;
        db.setFavourite (id, fav);
    }

    juce::int64 LibraryManager::addItem (LibraryItem item)
    {
        if (state.load() != State::Ready) return 0;
        item.id = db.insertItem (item);
        if (item.id != 0)
            items.push_back (item);
        return item.id;
    }

    int LibraryManager::addItems (std::vector<LibraryItem> newItems)
    {
        if (state.load() != State::Ready) return 0;
        int added = 0;
        db.begin();
        for (auto& it : newItems)
        {
            it.id = db.insertItem (it);
            if (it.id != 0) { items.push_back (it); ++added; }
        }
        db.commit();
        return added;
    }

    void LibraryManager::notePlayed (juce::int64 id)
    {
        if (state.load() != State::Ready) return;
        for (auto& it : items)
            if (it.id == id) { ++it.playCount; it.lastPlayed = juce::Time::currentTimeMillis(); }
        db.notePlayed (id);
    }

    std::unique_ptr<Pattern> LibraryManager::loadPattern (const LibraryItem& item)
    {
        juce::FileInputStream in ((juce::File (item.path)));
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in))
            return nullptr;

        auto p = std::make_unique<Pattern> (patternFromMidiFile (mf, item.startBeat, item.lengthBeats,
                                                                 ! GV_MELODIC, item.timeSigNum, item.timeSigDen));
        p->sourceBpm = item.bpm;
        return p;
    }
}
