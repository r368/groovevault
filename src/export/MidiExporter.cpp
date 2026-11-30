#include "MidiExporter.h"
#include <cmath>

namespace gv
{
    juce::MidiFile MidiExporter::render (const Pattern& p, double bpm, const juce::String& trackName,
                                         const std::array<int, 128>* remap)
    {
        juce::MidiMessageSequence seq;
        const auto tick = [] (double beat) { return std::round (beat * ticksPerQuarter); };

        if (trackName.isNotEmpty())
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, trackName), 0);
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jmax (1.0, bpm))), 0);
        seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (p.timeSigNum, p.timeSigDen), 0);

        const double L = p.lengthBeats;
        for (const auto& on : p.events)
        {
            if (! on.isNoteOn)
                continue;

            // Matching note-off: the next off for this note after the on, wrapping
            // around the loop; a wrapped off is clipped to the loop end.
            double offBeat = -1.0;
            for (const auto& off : p.events)
            {
                if (off.isNoteOn || off.note != on.note) continue;
                if (off.beat > on.beat) { offBeat = off.beat; break; }
            }
            if (offBeat < 0.0)
                offBeat = L;                     // wrapped (or missing) -> end of loop
            offBeat = juce::jmax (offBeat, on.beat + 1.0 / ticksPerQuarter);

            const int outNote = remap != nullptr ? (*remap)[(size_t) juce::jlimit (0, 127, on.note)] : on.note;
            if (! juce::isPositiveAndBelow (outNote, 128))
                continue;

            seq.addEvent (juce::MidiMessage::noteOn  (p.channel, outNote, (juce::uint8) on.velocity), tick (on.beat));
            seq.addEvent (juce::MidiMessage::noteOff (p.channel, outNote), tick (juce::jmin (offBeat, L)));
        }

        seq.addEvent (juce::MidiMessage::endOfTrack(), tick (L));
        seq.sort();
        seq.updateMatchedPairs();

        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (ticksPerQuarter);
        mf.addTrack (seq);
        return mf;
    }

    bool MidiExporter::writeToFile (const Pattern& p, double bpm, const juce::String& trackName, const juce::File& target,
                                    const std::array<int, 128>* remap)
    {
        auto mf = render (p, bpm, trackName, remap);
        target.getParentDirectory().createDirectory();
        target.deleteFile();
        juce::FileOutputStream out (target);
        if (! out.openedOk())
            return false;
        const bool ok = mf.writeTo (out, 1);
        out.flush();
        return ok;
    }

    juce::File MidiExporter::tempDir()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GrooveVault");
    }

    juce::String MidiExporter::safeFileName (const juce::String& name, double bpm)
    {
        auto base = juce::File::createLegalFileName (name).replaceCharacter (' ', '_');
        while (base.contains ("__")) base = base.replace ("__", "_");
        base = base.substring (0, 80);
        return base + "_" + juce::String (juce::roundToInt (bpm)) + "bpm.mid";
    }

    juce::File MidiExporter::tempFileFor (const juce::String& name, double bpm)
    {
        return tempDir().getChildFile (safeFileName (name, bpm));
    }

    void MidiExporter::cleanOldTempFiles()
    {
        const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::hours (24);
        for (const auto& f : tempDir().findChildFiles (juce::File::findFiles, false, "*.mid"))
            if (f.getLastModificationTime() < cutoff)
                f.deleteFile();
    }
}
