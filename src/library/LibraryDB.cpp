#include "LibraryDB.h"
#include "../../libs/sqlite/sqlite3.h"

namespace gv
{
    namespace
    {
        struct Stmt
        {
            sqlite3_stmt* s = nullptr;
            Stmt (sqlite3* db, const char* sql) { sqlite3_prepare_v2 (db, sql, -1, &s, nullptr); }
            ~Stmt() { sqlite3_finalize (s); }
            explicit operator bool() const { return s != nullptr; }

            void text (int i, const juce::String& v) { sqlite3_bind_text (s, i, v.toRawUTF8(), -1, SQLITE_TRANSIENT); }
            void real (int i, double v)              { sqlite3_bind_double (s, i, v); }
            void integer (int i, juce::int64 v)      { sqlite3_bind_int64 (s, i, v); }

            juce::String colText (int i) const { auto* t = sqlite3_column_text (s, i); return t ? juce::String::fromUTF8 ((const char*) t) : juce::String(); }
            double colReal (int i) const       { return sqlite3_column_double (s, i); }
            juce::int64 colInt (int i) const   { return sqlite3_column_int64 (s, i); }
        };
    }

    LibraryDB::~LibraryDB() { close(); }

    bool LibraryDB::open (const juce::File& dbFile)
    {
        close();
        dbFile.getParentDirectory().createDirectory();
        if (sqlite3_open (dbFile.getFullPathName().toRawUTF8(), &db) != SQLITE_OK)
        {
            close();
            return false;
        }

        exec ("PRAGMA journal_mode=WAL");
        exec ("PRAGMA synchronous=NORMAL");
        return exec (R"sql(
            CREATE TABLE IF NOT EXISTS items (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                name TEXT, source TEXT, licence TEXT, path TEXT,
                bpm REAL, ts_num INTEGER, ts_den INTEGER, bars REAL,
                start_beat REAL, length_beats REAL,
                style TEXT, tags TEXT, kind TEXT,
                favourite INTEGER DEFAULT 0, play_count INTEGER DEFAULT 0, last_played INTEGER DEFAULT 0);
            CREATE INDEX IF NOT EXISTS items_source ON items(source);
            CREATE TABLE IF NOT EXISTS history (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                ts INTEGER, item_id INTEGER, settings TEXT);
            CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT);
        )sql");
    }

    void LibraryDB::close()
    {
        if (db != nullptr)
            sqlite3_close (db);
        db = nullptr;
    }

    bool LibraryDB::exec (const char* sql)
    {
        if (db == nullptr) return false;
        char* err = nullptr;
        const bool ok = sqlite3_exec (db, sql, nullptr, nullptr, &err) == SQLITE_OK;
        if (err != nullptr)
        {
            DBG ("SQLite: " << err);
            sqlite3_free (err);
        }
        return ok;
    }

    int LibraryDB::countItemsFromSource (const juce::String& source)
    {
        if (db == nullptr) return 0;
        Stmt st (db, "SELECT COUNT(*) FROM items WHERE source = ?");
        if (! st) return 0;
        st.text (1, source);
        return sqlite3_step (st.s) == SQLITE_ROW ? (int) st.colInt (0) : 0;
    }

    juce::int64 LibraryDB::insertItem (const LibraryItem& it)
    {
        if (db == nullptr) return 0;
        Stmt st (db, "INSERT INTO items (name, source, licence, path, bpm, ts_num, ts_den, bars, start_beat, "
                     "length_beats, style, tags, kind) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)");
        if (! st) return 0;
        st.text (1, it.name);    st.text (2, it.source); st.text (3, it.licence); st.text (4, it.path);
        st.real (5, it.bpm);     st.integer (6, it.timeSigNum); st.integer (7, it.timeSigDen);
        st.real (8, it.bars);    st.real (9, it.startBeat); st.real (10, it.lengthBeats);
        st.text (11, it.style);  st.text (12, it.tags); st.text (13, it.kind);
        return sqlite3_step (st.s) == SQLITE_DONE ? sqlite3_last_insert_rowid (db) : 0;
    }

    std::vector<LibraryItem> LibraryDB::loadAllItems()
    {
        std::vector<LibraryItem> out;
        if (db == nullptr) return out;
        Stmt st (db, "SELECT id, name, source, licence, path, bpm, ts_num, ts_den, bars, start_beat, length_beats, "
                     "style, tags, kind, favourite, play_count, last_played FROM items ORDER BY id");
        if (! st) return out;

        while (sqlite3_step (st.s) == SQLITE_ROW)
        {
            LibraryItem it;
            it.id = st.colInt (0);        it.name = st.colText (1);    it.source = st.colText (2);
            it.licence = st.colText (3);  it.path = st.colText (4);    it.bpm = st.colReal (5);
            it.timeSigNum = (int) st.colInt (6); it.timeSigDen = (int) st.colInt (7);
            it.bars = st.colReal (8);     it.startBeat = st.colReal (9); it.lengthBeats = st.colReal (10);
            it.style = st.colText (11);   it.tags = st.colText (12);   it.kind = st.colText (13);
            it.favourite = st.colInt (14) != 0; it.playCount = (int) st.colInt (15); it.lastPlayed = st.colInt (16);
            out.push_back (std::move (it));
        }
        return out;
    }

    void LibraryDB::setFavourite (juce::int64 itemId, bool fav)
    {
        if (db == nullptr) return;
        Stmt st (db, "UPDATE items SET favourite = ? WHERE id = ?");
        if (! st) return;
        st.integer (1, fav ? 1 : 0); st.integer (2, itemId);
        sqlite3_step (st.s);
    }

    void LibraryDB::notePlayed (juce::int64 itemId)
    {
        if (db == nullptr) return;
        Stmt st (db, "UPDATE items SET play_count = play_count + 1, last_played = ? WHERE id = ?");
        if (! st) return;
        st.integer (1, juce::Time::currentTimeMillis()); st.integer (2, itemId);
        sqlite3_step (st.s);
    }

    juce::String LibraryDB::getMeta (const juce::String& key)
    {
        if (db == nullptr) return {};
        Stmt st (db, "SELECT value FROM meta WHERE key = ?");
        if (! st) return {};
        st.text (1, key);
        return sqlite3_step (st.s) == SQLITE_ROW ? st.colText (0) : juce::String();
    }

    void LibraryDB::setMeta (const juce::String& key, const juce::String& value)
    {
        if (db == nullptr) return;
        Stmt st (db, "INSERT OR REPLACE INTO meta (key, value) VALUES (?, ?)");
        if (! st) return;
        st.text (1, key); st.text (2, value);
        sqlite3_step (st.s);
    }
}
