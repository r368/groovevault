#include "UserImport.h"
#include "../export/MidiExporter.h"
#include <cmath>

namespace gv
{
    juce::String UserImport::Report::summary() const
    {
        juce::String s = "Imported " + juce::String (files) + (files == 1 ? " file" : " files") + " as "
                       + juce::String (items) + (items == 1 ? " groove" : " grooves") + ".";
        if (! failed.isEmpty())
            s << " Skipped " << failed.size() << " with no usable notes"
              << (failed.size() <= 3 ? " (" + failed.joinIntoString (", ") + ")" : juce::String()) << ".";
        return s;
    }

    juce::Array<juce::File> UserImport::findMidiFiles (const juce::File& folder)
    {
        juce::Array<juce::File> out;
        for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*.mid;*.midi", juce::File::findFiles))
            out.add (e.getFile());
        out.sort();
        return out;
    }

    double UserImport::tempoOf (const juce::MidiFile& mf, const juce::String& fileName)
    {
        juce::MidiMessageSequence tempos;
        mf.findAllTempoEvents (tempos);
        for (const auto* e : tempos)
            if (e->message.isTempoMetaEvent())
            {
                const double spq = e->message.getTempoSecondsPerQuarterNote();
                if (spq > 0.0) return juce::jlimit (30.0, 300.0, 60.0 / spq);
            }

        // "Trap beat 140bpm.mid", "Groove_92_BPM.mid"
        const auto lower = fileName.toLowerCase();
        const int at = lower.indexOf ("bpm");
        if (at > 0)
        {
            auto before = lower.substring (0, at).trimEnd().trimCharactersAtEnd ("_- ");
            int start = before.length();
            while (start > 0 && juce::CharacterFunctions::isDigit (before[start - 1])) --start;
            const int v = before.substring (start).getIntValue();
            if (v >= 40 && v <= 250) return v;
        }
        return 120.0;
    }

    namespace
    {
        juce::String categoryFor (const juce::File& f, const juce::File& base)
        {
            juce::String cat;
            if (base.isDirectory() && f.isAChildOf (base))
            {
                const auto rel = f.getParentDirectory().getRelativePathFrom (base);
                cat = rel == "." ? base.getFileName() : rel.upToFirstOccurrenceOf (juce::File::getSeparatorString(), false, false);
            }
            if (cat.isEmpty()) cat = f.getParentDirectory().getFileName();
            cat = cat.replaceCharacters ("_-", "  ").trim();
            return cat.isEmpty() ? juce::String ("my beats") : cat.toLowerCase().substring (0, 24);
        }
    }

    UserImport::Report UserImport::importFiles (LibraryManager& lib, const juce::Array<juce::File>& files,
                                                const juce::File& baseFolder, const DrumMap* sourceMap)
    {
        Report rep;
        const bool drums = ! GV_MELODIC;
        const auto destRoot = LibraryManager::getRootDir().getChildFile ("My MIDI");
        std::vector<LibraryItem> toAdd;

        auto mapper = [sourceMap] (int note) -> int
        {
            if (sourceMap != nullptr)
            {
                Lane l;
                if (sourceMap->laneForNote (note, l)) return internalNoteForLane (l);
            }
            return normaliseDrumNoteToGM (note);
        };

        for (auto& f : files)
        {
            juce::FileInputStream in (f);
            juce::MidiFile mf;
            if (! in.openedOk() || ! mf.readFrom (in)) { rep.failed.add (f.getFileName()); continue; }

            int num = 4, den = 4;
            {
                juce::MidiMessageSequence sigs;
                mf.findAllTimeSigEvents (sigs);
                for (const auto* e : sigs)
                    if (e->message.isTimeSignatureMetaEvent()) { e->message.getTimeSignatureInfo (num, den); break; }
                if (num < 1 || (den != 2 && den != 4 && den != 8 && den != 16)) { num = 4; den = 4; }
            }

            const double bpm   = tempoOf (mf, f.getFileNameWithoutExtension());
            const double qpb   = 4.0 * num / den;
            const double total = midiFileLengthBeats (mf);
            if (total <= 0.0) { rep.failed.add (f.getFileName()); continue; }
            const int bars = juce::jmax (1, (int) std::ceil (total / qpb - 0.05));

            auto pattern = drums ? patternFromMidiFile (mf, 0.0, bars * qpb, true, num, den, mapper)
                                 : patternFromMidiFile (mf, 0.0, bars * qpb, false, num, den);
            if (pattern.events.empty()) { rep.failed.add (f.getFileName()); continue; }

            const auto category = categoryFor (f, baseFolder);
            const auto name = f.getFileNameWithoutExtension().replaceCharacters ("_", " ").trim();
            auto dest = destRoot.getChildFile (juce::File::createLegalFileName (category))
                                .getChildFile (juce::File::createLegalFileName (name) + ".mid");
            dest.getParentDirectory().createDirectory();
            dest = dest.getNonexistentSibling (false);
            if (! MidiExporter::writeToFile (pattern, bpm, name, dest)) { rep.failed.add (f.getFileName()); continue; }

            LibraryItem it;
            it.name = name;
            it.source = source;
            it.licence = "Your own";
            it.path = dest.getFullPathName();
            it.bpm = bpm;
            it.timeSigNum = num;
            it.timeSigDen = den;
            it.bars = bars;
            it.startBeat = 0.0;
            it.lengthBeats = bars * qpb;
            it.style = category;
            it.kind = drums ? (name.toLowerCase().contains ("fill") ? "fill" : "beat") : "melodic";
            it.tags = "my midi " + category + " " + f.getParentDirectory().getFileName().toLowerCase();
            toAdd.push_back (it);

            // Long beats also get 4-bar loops, like the bundled performances.
            if (drums && it.kind == "beat" && bars > 8)
                for (int start = 0, made = 0; start + 4 <= bars && made < 8; start += 4, ++made)
                {
                    auto slice = it;
                    slice.name = name + " - bars " + juce::String (start + 1) + "-" + juce::String (start + 4);
                    slice.bars = 4;
                    slice.startBeat = start * qpb;
                    slice.lengthBeats = 4 * qpb;
                    slice.tags += " slice";
                    toAdd.push_back (slice);
                }
            ++rep.files;
        }

        rep.items = lib.addItems (std::move (toAdd));
        return rep;
    }
}
