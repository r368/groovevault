#include "Importer.h"
#include "../engine/Pattern.h"
#include <algorithm>
#include <cmath>

namespace gv
{
    juce::StringArray Importer::parseCsvLine (const juce::String& line)
    {
        juce::StringArray out;
        juce::String cur;
        bool quoted = false;
        for (auto p = line.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == '"') quoted = ! quoted;
            else if (c == ',' && ! quoted) { out.add (cur); cur.clear(); }
            else cur += juce::String::charToString (c);
        }
        out.add (cur.trim());
        return out;
    }

    void Importer::parseTimeSig (const juce::String& text, int& num, int& den)
    {
        auto t = text.replaceCharacter ('/', '-');
        num = juce::jmax (1, t.upToFirstOccurrenceOf ("-", false, false).getIntValue());
        den = juce::jmax (1, t.fromFirstOccurrenceOf ("-", false, false).getIntValue());
        if (den != 2 && den != 4 && den != 8 && den != 16) { num = 4; den = 4; }
    }

    namespace
    {
        struct Csv
        {
            juce::StringArray header;
            std::vector<juce::StringArray> rows;

            explicit Csv (const juce::File& f)
            {
                juce::StringArray lines;
                f.readLines (lines);
                for (auto& l : lines)
                {
                    if (l.trim().isEmpty()) continue;
                    if (header.isEmpty()) header = Importer::parseCsvLine (l);
                    else rows.push_back (Importer::parseCsvLine (l));
                }
            }

            juce::String get (const juce::StringArray& row, const char* col) const
            {
                const int i = header.indexOf (col);
                return i >= 0 && i < row.size() ? row[i] : juce::String();
            }
        };

        bool loadMidi (const juce::File& f, juce::MidiFile& mf)
        {
            juce::FileInputStream in (f);
            return in.openedOk() && mf.readFrom (in);
        }

        std::vector<double> onsetBeats (const juce::MidiFile& mf)
        {
            std::vector<double> out;
            const double tpq = mf.getTimeFormat() > 0 ? (double) mf.getTimeFormat() : 480.0;
            for (int t = 0; t < mf.getNumTracks(); ++t)
                for (auto* e : *mf.getTrack (t))
                    if (e->message.isNoteOn())
                        out.push_back (e->message.getTimeStamp() / tpq);
            std::sort (out.begin(), out.end());
            return out;
        }

        int countIn (const std::vector<double>& onsets, double from, double to)
        {
            auto a = std::lower_bound (onsets.begin(), onsets.end(), from - 1.0e-6);
            auto b = std::lower_bound (onsets.begin(), onsets.end(), to - 1.0e-6);
            return (int) (b - a);
        }

        juce::String capitalise (juce::String s)
        {
            s = s.replaceCharacter ('-', ' ').replaceCharacter ('_', ' ');
            return s.substring (0, 1).toUpperCase() + s.substring (1);
        }

        int indexGmd (LibraryDB& db, const juce::File& root, const Importer::Progress& progress)
        {
            const Csv csv (root.getChildFile ("info.csv"));
            int added = 0;
            const int total = (int) csv.rows.size();

            for (int r = 0; r < total; ++r)
            {
                const auto& row = csv.rows[(size_t) r];
                const auto midiFile = root.getChildFile (csv.get (row, "midi_filename"));
                juce::MidiFile mf;
                if (! midiFile.existsAsFile() || ! loadMidi (midiFile, mf))
                    continue;

                LibraryItem base;
                base.source  = sources::gmd;
                base.licence = "CC BY 4.0";
                base.path    = midiFile.getFullPathName();
                base.bpm     = csv.get (row, "bpm").getDoubleValue();
                Importer::parseTimeSig (csv.get (row, "time_signature"), base.timeSigNum, base.timeSigDen);
                base.kind    = csv.get (row, "beat_type").toLowerCase();

                const auto style   = csv.get (row, "style");                     // e.g. "funk/groove1"
                base.style         = style.upToFirstOccurrenceOf ("/", false, false).toLowerCase();
                const auto grooveN = style.fromFirstOccurrenceOf ("/", false, false);
                const auto drummer = csv.get (row, "drummer").replace ("drummer", "D");
                const auto take    = csv.get (row, "id").fromLastOccurrenceOf ("/", false, false);
                base.tags = style.replaceCharacter ('/', ' ') + " " + csv.get (row, "drummer") + " "
                          + csv.get (row, "session").fromLastOccurrenceOf ("/", false, false);

                const juce::String baseName = (capitalise (base.style) + " " + grooveN).trim() + " - " + drummer + " #" + take;

                const double qpb        = base.quartersPerBar();
                const double totalBeats = juce::jmax (qpb, midiFileLengthBeats (mf));
                const int    fullBars   = juce::jmax (1, (int) std::ceil (totalBeats / qpb - 0.05));
                const auto   onsets     = onsetBeats (mf);

                // The full performance.
                auto full = base;
                full.name        = baseName;
                full.bars        = fullBars;
                full.startBeat   = 0.0;
                full.lengthBeats = fullBars * qpb;
                if (db.insertItem (full) != 0) ++added;

                // 2- and 4-bar loop slices of beats (fills stay whole).
                if (base.kind == "beat")
                {
                    for (int sliceBars : { 4, 2 })
                    {
                        int made = 0;
                        for (int startBar = 0; startBar + sliceBars <= fullBars && made < 8; startBar += sliceBars)
                        {
                            const double s = startBar * qpb, len = sliceBars * qpb;
                            if (s + len > totalBeats + 0.5 * qpb) break;
                            if (countIn (onsets, s, s + len) < 4 * sliceBars) continue;

                            auto slice = base;
                            slice.name        = baseName + " - bars " + juce::String (startBar + 1) + "-" + juce::String (startBar + sliceBars);
                            slice.bars        = sliceBars;
                            slice.startBeat   = s;
                            slice.lengthBeats = len;
                            slice.tags       += " slice";
                            if (db.insertItem (slice) != 0) { ++added; ++made; }
                        }
                    }
                }

                if (progress && (r % 10 == 0)) progress (0.3f + 0.7f * (float) r / (float) juce::jmax (1, total));
            }
            return added;
        }

        int indexMelodic (LibraryDB& db, const juce::File& root, const Importer::Progress& progress)
        {
            const Csv csv (root.getChildFile ("info.csv"));
            int added = 0;
            const int total = (int) csv.rows.size();

            for (int r = 0; r < total; ++r)
            {
                const auto& row = csv.rows[(size_t) r];
                const auto midiFile = root.getChildFile (csv.get (row, "midi_filename"));
                if (! midiFile.existsAsFile())
                    continue;

                LibraryItem it;
                it.source  = sources::melodic;
                it.licence = "Original (Red Media)";
                it.path    = midiFile.getFullPathName();
                it.bpm     = csv.get (row, "bpm").getDoubleValue();
                Importer::parseTimeSig (csv.get (row, "time_signature"), it.timeSigNum, it.timeSigDen);
                it.kind    = csv.get (row, "kind").toLowerCase();
                it.style   = csv.get (row, "style").toLowerCase();
                it.bars    = juce::jmax (1, csv.get (row, "bars").getIntValue());
                it.startBeat   = 0.0;
                it.lengthBeats = it.bars * it.quartersPerBar();
                const auto key  = csv.get (row, "key");
                const auto prog = csv.get (row, "progression");
                it.tags = key + " " + prog + " " + (key.endsWith ("m") ? "minor" : "major");
                it.name = key + " " + prog + " - " + capitalise (it.style) + " " + it.kind;

                if (db.insertItem (it) != 0) ++added;
                if (progress && (r % 20 == 0)) progress (0.3f + 0.7f * (float) r / (float) juce::jmax (1, total));
            }
            return added;
        }
    }

    int Importer::installBundledPack (LibraryDB& db, const void* zipData, size_t zipSize,
                                      const juce::File& libraryRoot, Pack pack, const Progress& progress)
    {
        if (zipData == nullptr || zipSize == 0)
            return 0;

        if (progress) progress (0.02f);

        juce::MemoryInputStream zipStream (zipData, zipSize, false);
        juce::ZipFile zip (zipStream);
        libraryRoot.createDirectory();
        // Unpack entry by entry. The GMD zip carries macOS "Icon\r" files whose names Windows
        // can't write; skip anything like that instead of failing the whole pack.
        int written = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* e = zip.getEntry (i);
            if (e == nullptr) continue;
            const auto& name = e->filename;
            const auto leaf = name.fromLastOccurrenceOf ("/", false, false);
            bool bad = leaf == "Icon\r" || leaf.startsWith ("._") || name.contains ("__MACOSX");
            for (auto p = name.getCharPointer(); ! bad && ! p.isEmpty(); ++p)
                bad = *p < 32 || juce::String (":*?\"<>|").containsChar (*p);
            if (bad) continue;
            if (zip.uncompressEntry (i, libraryRoot, true).wasOk() && ! name.endsWithChar ('/'))
                ++written;
        }
        if (written == 0)
            return 0;

        if (progress) progress (0.3f);

        db.begin();
        const int added = pack == Pack::GrooveMidiDataset
                        ? indexGmd (db, libraryRoot.getChildFile ("groove"), progress)
                        : indexMelodic (db, libraryRoot.getChildFile ("melodic"), progress);
        db.commit();

        if (progress) progress (1.0f);
        return added;
    }
}
