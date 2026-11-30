#include "ClipConverter.h"
#include <cmath>

namespace gv
{
    void ClipConverter::clear()
    {
        midi.clear();
        sourceFile = juce::File();
        name.clear();
        notes.clear();
        assignment.clear();
        loaded = false;
    }

    bool ClipConverter::load (const juce::File& file, juce::String& error)
    {
        juce::FileInputStream in (file);
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in))
        {
            error = "Couldn't read " + file.getFileName() + " as a MIDI file.";
            return false;
        }
        if (! loadFromMidi (mf, file.getFileNameWithoutExtension(), error))
            return false;
        sourceFile = file;
        return true;
    }

    bool ClipConverter::loadFromMidi (const juce::MidiFile& mf, const juce::String& clipName, juce::String& error)
    {
        clear();
        midi = mf;
        name = clipName;

        std::map<int, NoteStat> stats;
        bool tempoFound = false, sigFound = false;
        for (int t = 0; t < mf.getNumTracks(); ++t)
        {
            for (auto* e : *mf.getTrack (t))
            {
                const auto& m = e->message;
                if (m.isNoteOn())
                {
                    auto& s = stats[m.getNoteNumber()];
                    s.note = m.getNoteNumber();
                    ++s.hits;
                    s.minVel = std::min (s.minVel, (int) m.getVelocity());
                    s.maxVel = std::max (s.maxVel, (int) m.getVelocity());
                }
                else if (m.isTempoMetaEvent() && ! tempoFound)
                {
                    bpm = 60.0 / m.getTempoSecondsPerQuarterNote();
                    tempoFound = true;
                }
                else if (m.isTimeSignatureMetaEvent() && ! sigFound)
                {
                    m.getTimeSignatureInfo (tsNum, tsDen);
                    sigFound = true;
                }
            }
        }

        if (stats.empty())
        {
            error = "That clip has no notes.";
            return false;
        }

        for (auto& [n, s] : stats) notes.push_back (s);

        const double qpb = 4.0 * tsNum / std::max (1, tsDen);
        const double len = std::max (qpb, midiFileLengthBeats (mf));
        lengthBeats = std::ceil (len / qpb - 0.01) * qpb;   // whole bars
        loaded = true;
        return true;
    }

    int ClipConverter::getBars() const noexcept
    {
        const double qpb = 4.0 * tsNum / std::max (1, tsDen);
        return (int) std::round (lengthBeats / qpb);
    }

    void ClipConverter::autoAssign (const DrumMap& source)
    {
        const auto gmMap = DrumMap::generalMidi();
        assignment.clear();
        for (auto& s : notes)
        {
            Lane l;
            if (source.laneForNote (s.note, l) || gmMap.laneForNote (s.note, l))
                assignment[s.note] = (int) l;
            else
                assignment[s.note] = ignore;
        }
    }

    int ClipConverter::getAssignment (int note) const
    {
        auto it = assignment.find (note);
        return it != assignment.end() ? it->second : ignore;
    }

    int ClipConverter::numUnassigned() const
    {
        int n = 0;
        for (auto& s : notes) if (getAssignment (s.note) == ignore) ++n;
        return n;
    }

    std::unique_ptr<Pattern> ClipConverter::buildPattern() const
    {
        if (! loaded) return nullptr;
        auto p = std::make_unique<Pattern> (patternFromMidiFile (midi, 0.0, lengthBeats, true, tsNum, tsDen,
            [this] (int note)
            {
                const int lane = getAssignment (note);
                return lane == ignore ? -1 : internalNoteForLane ((Lane) lane);
            }));
        p->sourceBpm = bpm;
        return p;
    }

    juce::String ClipConverter::assignmentsToString() const
    {
        juce::StringArray parts;
        for (auto& [note, lane] : assignment)
            parts.add (juce::String (note) + ":" + juce::String (lane));
        return parts.joinIntoString (",");
    }

    void ClipConverter::assignmentsFromString (const juce::String& s)
    {
        juce::StringArray parts;
        parts.addTokens (s, ",", "");
        for (auto& p : parts)
        {
            const int note = p.upToFirstOccurrenceOf (":", false, false).getIntValue();
            const int lane = p.fromFirstOccurrenceOf (":", false, false).getIntValue();
            if (juce::isPositiveAndBelow (note, 128) && lane >= ignore && lane < numLanes)
                assignment[note] = lane;
        }
    }
}
