#include "ClipWriter.h"
#include <cmath>

namespace hm
{
    juce::MidiFile ClipWriter::render (const std::vector<NoteEvent>& events, double lengthBeats, double bpm,
                                       int num, int den, const juce::String& trackName)
    {
        juce::MidiMessageSequence seq;
        const auto tick = [] (double beat) { return std::round (beat * ticksPerQuarter); };

        if (trackName.isNotEmpty())
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, trackName), 0);
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jmax (1.0, bpm))), 0);
        seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (juce::jmax (1, num), juce::jmax (1, den)), 0);

        for (const auto& e : events)
        {
            if (e.note < 0 || e.note > 127 || e.beat >= lengthBeats) continue;
            const double end = juce::jmin (lengthBeats, e.beat + juce::jmax (1.0 / ticksPerQuarter, e.length));
            seq.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) juce::jlimit (1, 127, e.velocity)), tick (e.beat));
            // Note-offs one tick early so back-to-back repeats of the same note never overlap.
            seq.addEvent (juce::MidiMessage::noteOff (1, e.note), juce::jmax (tick (e.beat) + 1.0, tick (end) - 1.0));
        }
        seq.addEvent (juce::MidiMessage::endOfTrack(), tick (lengthBeats));
        seq.sort();
        seq.updateMatchedPairs();

        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (ticksPerQuarter);
        mf.addTrack (seq);
        return mf;
    }

    juce::File ClipWriter::tempDir()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GrooveVaultHarmony");
    }

    juce::File ClipWriter::writeTemp (const std::vector<NoteEvent>& events, double lengthBeats, double bpm,
                                      int num, int den, const juce::String& name)
    {
        auto base = juce::File::createLegalFileName (name).replaceCharacters (" /", "__");
        while (base.contains ("__")) base = base.replace ("__", "_");
        base = base.substring (0, 90) + "_" + juce::String (juce::roundToInt (bpm)) + "bpm.mid";

        auto target = tempDir().getChildFile (base);
        tempDir().createDirectory();
        target.deleteFile();

        auto mf = render (events, lengthBeats, bpm, num, den, name);
        juce::FileOutputStream out (target);
        if (! out.openedOk() || ! mf.writeTo (out, 1))
            return {};
        out.flush();
        return target;
    }

    void ClipWriter::cleanOldTempFiles()
    {
        const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::hours (24);
        for (const auto& f : tempDir().findChildFiles (juce::File::findFiles, false, "*.mid"))
            if (f.getLastModificationTime() < cutoff)
                f.deleteFile();
    }
}
