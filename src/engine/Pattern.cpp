#include "Pattern.h"
#include "DrumMap.h"
#include <algorithm>
#include <cmath>

namespace gv
{
    void Pattern::sortEvents()
    {
        std::stable_sort (events.begin(), events.end(), [] (const PatternEvent& a, const PatternEvent& b)
        {
            if (a.beat < b.beat) return true;
            if (b.beat < a.beat) return false;
            return (! a.isNoteOn) && b.isNoteOn;   // offs first
        });
    }

    double midiFileLengthBeats (const juce::MidiFile& file)
    {
        const double tpq = file.getTimeFormat() > 0 ? (double) file.getTimeFormat() : 480.0;
        double last = 0.0;
        for (int t = 0; t < file.getNumTracks(); ++t)
            if (auto* track = file.getTrack (t))
                for (auto* e : *track)
                    if (e->message.isNoteOnOrOff())
                        last = std::max (last, e->message.getTimeStamp() / tpq);
        return last;
    }

    Pattern patternFromMidiFile (const juce::MidiFile& file, double startBeat, double lengthBeats,
                                 bool drumMode, int timeSigNum, int timeSigDen,
                                 const std::function<int (int)>& noteMapper)
    {
        Pattern p;
        p.lengthBeats = std::max (0.25, lengthBeats);
        p.channel     = drumMode ? 10 : 1;
        p.timeSigNum  = timeSigNum;
        p.timeSigDen  = timeSigDen;

        // Timestamps in a MidiFile are ticks; ticks / ticksPerQuarter = beats,
        // which is exactly the tempo-free unit we want.
        const double tpq = file.getTimeFormat() > 0 ? (double) file.getTimeFormat() : 480.0;
        const double endBeat = startBeat + p.lengthBeats;
        constexpr double drumNoteLength = 0.125;   // 1/32 note

        for (int t = 0; t < file.getNumTracks(); ++t)
        {
            juce::MidiMessageSequence seq (*file.getTrack (t));
            seq.updateMatchedPairs();

            for (int i = 0; i < seq.getNumEvents(); ++i)
            {
                auto* e = seq.getEventPointer (i);
                const auto& m = e->message;
                if (! m.isNoteOn())
                    continue;

                const double onBeat = m.getTimeStamp() / tpq;
                if (onBeat < startBeat - 1.0e-6 || onBeat >= endBeat - 1.0e-6)
                    continue;

                const double rel = std::max (0.0, onBeat - startBeat);
                const int note = noteMapper ? noteMapper (m.getNoteNumber())
                               : drumMode   ? normaliseDrumNoteToGM (m.getNoteNumber())
                                            : m.getNoteNumber();
                if (! juce::isPositiveAndBelow (note, 128))
                    continue;

                double len;
                if (drumMode)
                    len = drumNoteLength;
                else if (e->noteOffObject != nullptr)
                    len = e->noteOffObject->message.getTimeStamp() / tpq - onBeat;
                else
                    len = 0.5;

                len = std::clamp (len, 0.02, p.lengthBeats - 0.01);

                p.events.push_back ({ rel, true, note, std::clamp ((int) m.getVelocity(), 1, 127) });

                // Note-off wraps around the loop end if needed.
                const double offBeat = std::fmod (rel + len, p.lengthBeats);
                p.events.push_back ({ offBeat, false, note, 0 });
            }
        }

        p.sortEvents();
        return p;
    }
}
