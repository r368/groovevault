// GrooveVault unit tests: recommender, retiming, bar-switching, exporter, drum map, importer.
// Run: build/GrooveVaultTests_artefacts/<Config>/GrooveVaultTests

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "../src/engine/Pattern.h"
#include "../src/engine/DrumMap.h"
#include "../src/engine/GroovePlayer.h"
#include "../src/engine/KitSampler.h"
#include "../src/engine/PolySynth.h"
#include "../src/engine/ClipConverter.h"
#include "../src/engine/AudioToMidi.h"
#include "../src/library/Recommender.h"
#include "../src/library/Importer.h"
#include "../src/library/GrooveSearch.h"
#include "../src/export/MidiExporter.h"
#include <cmath>
#include <iostream>
#include <map>
#include <tuple>
#include <set>

using namespace gv;

namespace
{
    std::unique_ptr<Pattern> quarterNotes (int note, double lengthBeats = 4.0)
    {
        auto p = std::make_unique<Pattern>();
        p->lengthBeats = lengthBeats;
        for (int b = 0; b < (int) lengthBeats; ++b)
        {
            p->events.push_back ({ (double) b, true, note, 100 });
            p->events.push_back ({ b + 0.1, false, note, 0 });
        }
        p->sortEvents();
        return p;
    }


    // Plays a pattern on the built-in kit into an audio buffer (a stand-in for a drum loop recording).
    juce::AudioBuffer<float> renderLoop (const Pattern& p, double bpm, double sr)
    {
        KitSampler kit;
        kit.prepare (sr);
        const int total = (int) std::lround (p.lengthBeats * 60.0 / bpm * sr);
        juce::AudioBuffer<float> out (2, total);
        out.clear();
        constexpr int block = 512;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = std::min (block, total - pos);
            juce::MidiBuffer mb;
            for (auto& e : p.events)
            {
                const int at = (int) std::lround (e.beat * 60.0 / bpm * sr);
                if (e.isNoteOn && at >= pos && at < pos + n)
                    mb.addEvent (juce::MidiMessage::noteOn (10, e.note, (juce::uint8) e.velocity), at - pos);
            }
            juce::AudioBuffer<float> sub (out.getArrayOfWritePointers(), 2, pos, n);
            kit.render (sub, mb);
        }
        return out;
    }

    // Drum class of a GM note for scoring transcriptions: 0 kick, 1 snare, 2 hats, -1 other.
    int drumClass (int note)
    {
        if (note == 35 || note == 36) return 0;
        if (note == 37 || note == 38 || note == 39 || note == 40) return 1;
        if (note == 42 || note == 44 || note == 46 || note == 34) return 2;
        if (note == 49 || note == 51 || note == 52 || note == 53 || note == 55 || note == 57 || note == 59) return 2;   // cymbals read as hats
        return -1;
    }

    // F1 per class between two sets of quantised hits.
    std::array<float, 3> classF1 (const Pattern& truth, const Pattern& got, std::array<int, 3>* truthCounts = nullptr)
    {
        std::array<float, 3> f1 {};
        for (int c = 0; c < 3; ++c)
        {
            std::set<int> t, g;
            for (auto& e : truth.events) if (e.isNoteOn && e.velocity >= 45 && drumClass (e.note) == c) t.insert ((int) std::lround (e.beat * 4.0));
            for (auto& e : got.events)   if (e.isNoteOn && drumClass (e.note) == c) g.insert ((int) std::lround (e.beat * 4.0));
            int both = 0;
            for (int x : g) if (t.count (x)) ++both;
            if (truthCounts) (*truthCounts)[(size_t) c] = (int) t.size();
            // Ghost notes in the truth may be found or not; neither counts.
            for (auto& e : truth.events)
                if (e.isNoteOn && e.velocity < 45 && drumClass (e.note) == c)
                    g.erase ((int) std::lround (e.beat * 4.0));
            f1[(size_t) c] = (t.empty() && g.empty()) ? 1.0f : (2.0f * both) / (float) (t.size() + g.size());
        }
        return f1;
    }

    struct Hit { juce::int64 sample; int note; };

    // Runs the player against a fake host playing from ppq 0 for `seconds`.
    std::vector<Hit> runHost (GroovePlayer& pl, double bpm, double sr, int block, double seconds,
                              std::function<void (juce::int64)> beforeBlock = {})
    {
        std::vector<Hit> hits;
        pl.prepare (sr);
        const juce::int64 total = (juce::int64) (seconds * sr);
        for (juce::int64 pos = 0; pos < total; pos += block)
        {
            if (beforeBlock) beforeBlock (pos);
            TransportInfo t;
            t.hasHost = true; t.hostPlaying = true; t.bpm = bpm;
            t.ppq = (double) pos / sr * bpm / 60.0;
            t.lastBarStart = std::floor (t.ppq / 4.0) * 4.0;
            juce::MidiBuffer mb;
            pl.process (t, block, mb);
            for (const auto m : mb)
                if (m.getMessage().isNoteOn())
                    hits.push_back ({ pos + m.samplePosition, m.getMessage().getNoteNumber() });
            pl.collectGarbage();
        }
        return hits;
    }
}

class RecommenderTests final : public juce::UnitTest
{
public:
    RecommenderTests() : juce::UnitTest ("Recommender", "GrooveVault") {}

    void runTest() override
    {
        beginTest ("tempo distance counts half and double time");
        expectWithinAbsoluteError (Recommender::tempoDistance (100.0, 85.0), 15.0, 1e-9);
        expectWithinAbsoluteError (Recommender::tempoDistance (170.0, 85.0), 0.0, 1e-9);
        expectWithinAbsoluteError (Recommender::tempoDistance (45.0, 90.0), 0.0, 1e-9);
        expectWithinAbsoluteError (Recommender::tempoDistance (92.0, 90.0), 2.0, 1e-9);

        beginTest ("ranking orders by fit with style bonus");
        LibraryItem a, b, c, d;
        a.id = 1; a.bpm = 120; a.style = "rock";
        b.id = 2; b.bpm = 91;  b.style = "funk";
        c.id = 3; c.bpm = 180; c.style = "funk";   // half time = 90
        d.id = 4; d.bpm = 94;  d.style = "hiphop";
        std::vector<const LibraryItem*> items { &a, &b, &c, &d };

        auto r = Recommender::rank (items, 90.0, {}, 50);
        expectEquals ((int) r.size(), 4);
        expectEquals ((int) items[(size_t) r[0]]->id, 3);
        expectEquals ((int) items[(size_t) r[1]]->id, 2);
        expectEquals ((int) items[(size_t) r[3]]->id, 1);

        auto r2 = Recommender::rank (items, 90.0, "hiphop", 2);
        expectEquals ((int) r2.size(), 2);
        expectEquals ((int) items[(size_t) r2[0]]->id, 3);   // 0
        expectEquals ((int) items[(size_t) r2[1]]->id, 4);   // 4 - bonus 4 = 0, id tie-break after 3

        beginTest ("one performance can't fill the list");
        std::vector<LibraryItem> slices (6);
        std::vector<const LibraryItem*> sp;
        for (int i = 0; i < 6; ++i)
        {
            slices[(size_t) i].id = 10 + i; slices[(size_t) i].bpm = 90.0;
            slices[(size_t) i].path = i < 5 ? "same.mid" : "other.mid";
            sp.push_back (&slices[(size_t) i]);
        }
        auto r3 = Recommender::rank (sp, 90.0, {}, 50, 2);
        expectEquals ((int) r3.size(), 3);
    }
};

class PlayerTests final : public juce::UnitTest
{
public:
    PlayerTests() : juce::UnitTest ("GroovePlayer", "GrooveVault") {}

    void runTest() override
    {
        const double sr = 48000.0;

        for (double bpm : { 85.0, 100.0, 137.3 })
        {
            for (int block : { 64, 441, 512 })
            {
                beginTest ("retimes to host BPM " + juce::String (bpm) + " / block " + juce::String (block));
                GroovePlayer pl;
                pl.setPattern (quarterNotes (36));
                const auto hits = runHost (pl, bpm, sr, block, 10.0);

                const double spb = sr * 60.0 / bpm;
                const int expected = (int) std::floor (10.0 * sr / spb - 1.0e-9) + 1;
                expect (std::abs ((int) hits.size() - expected) <= 1, "hit count " + juce::String ((int) hits.size()) + " vs " + juce::String (expected));
                bool ok = true;
                for (size_t i = 0; i < hits.size(); ++i)
                    if (std::abs ((double) hits[i].sample - (double) i * spb) > 1.0) ok = false;
                expect (ok, "every note-on lands on its beat within one sample, no doubles across block edges");
            }
        }

        beginTest ("switches to a new pattern on the next bar");
        {
            GroovePlayer pl;
            pl.setPattern (quarterNotes (36));
            const double bpm = 120.0, spb = sr * 60.0 / bpm;   // 24000 samples per beat
            const auto switchAt = (juce::int64) (spb * 5.5);   // mid bar 2
            bool sent = false;
            const auto hits = runHost (pl, bpm, sr, 512, 6.0, [&] (juce::int64 pos)
            {
                if (! sent && pos >= switchAt) { pl.setPattern (quarterNotes (38)); sent = true; }
            });

            juce::int64 firstSnare = -1, lastKick = -1;
            for (auto& h : hits)
            {
                if (h.note == 38 && firstSnare < 0) firstSnare = h.sample;
                if (h.note == 36) lastKick = h.sample;
            }
            expect (std::abs ((double) firstSnare - 8.0 * spb) <= 1.0, "new pattern starts at bar 3 (beat 8): " + juce::String (firstSnare));
            expect (lastKick < firstSnare, "old pattern stops at the bar line");
        }

        beginTest ("switch instantly");
        {
            GroovePlayer pl;
            pl.switchInstantly.store (true);
            pl.setPattern (quarterNotes (36));
            const double bpm = 120.0, spb = sr * 60.0 / bpm;
            bool sent = false;
            const auto hits = runHost (pl, bpm, sr, 512, 4.0, [&] (juce::int64 pos)
            {
                if (! sent && pos >= (juce::int64) (spb * 2.5)) { pl.setPattern (quarterNotes (38)); sent = true; }
            });
            juce::int64 firstSnare = -1;
            for (auto& h : hits) if (h.note == 38) { firstSnare = h.sample; break; }
            expect (std::abs ((double) firstSnare - 3.0 * spb) <= 1.0, "next beat after switching instantly");
        }

        beginTest ("audition clock when the DAW is stopped");
        {
            GroovePlayer pl;
            pl.prepare (sr);
            pl.setPattern (quarterNotes (36));
            pl.useHostTempo.store (false);
            pl.manualBpm.store (90.0);
            pl.auditioning.store (true);
            int ons = 0;
            bool onBeat = true;
            for (juce::int64 pos = 0; pos < (juce::int64) (sr * 4.0); pos += 256)
            {
                TransportInfo t; t.hasHost = true; t.hostPlaying = false; t.bpm = 140.0;
                juce::MidiBuffer mb;
                pl.process (t, 256, mb);
                for (const auto m : mb)
                    if (m.getMessage().isNoteOn())
                        onBeat = onBeat && std::abs ((double) (pos + m.samplePosition) - ons++ * sr * 60.0 / 90.0) <= 1.0;
            }
            // Beats 0..6 at 90 BPM: beat 6 falls on the very last sample of the 4 s window.
            expect (ons == 6 || ons == 7, "audition note count " + juce::String (ons));
            expect (onBeat, "audition clock runs at the manual BPM (90), not the host's 140");
        }
    }
};

class KitTests final : public juce::UnitTest
{
public:
    KitTests() : juce::UnitTest ("Built-in sounds", "GrooveVault") {}

    void runTest() override
    {
        beginTest ("every GM drum note makes sound");
        KitSampler kit;
        kit.prepare (48000.0);
        for (int note : { 36, 37, 38, 39, 42, 44, 46, 41, 45, 48, 49, 51, 53 })
        {
            juce::AudioBuffer<float> buf (2, 4800);
            buf.clear();
            juce::MidiBuffer mb;
            mb.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) 110), 0);
            kit.render (buf, mb);
            const float peak = buf.getMagnitude (0, 0, buf.getNumSamples());
            expect (peak > 0.05f && peak < 1.5f, "note " + juce::String (note) + " peak " + juce::String (peak));
        }

        beginTest ("poly synth plays a chord");
        PolySynth synth;
        synth.prepare (48000.0, 512);
        juce::AudioBuffer<float> buf (2, 9600);
        buf.clear();
        juce::MidiBuffer mb;
        for (int n : { 60, 64, 67 }) mb.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
        synth.render (buf, mb);
        const float peak = buf.getMagnitude (0, 0, buf.getNumSamples());
        expect (peak > 0.05f && peak < 1.5f, "synth peak " + juce::String (peak));
    }
};

class ExportTests final : public juce::UnitTest
{
public:
    ExportTests() : juce::UnitTest ("MidiExporter + DrumMap", "GrooveVault") {}

    void runTest() override
    {
        beginTest ("GMD notes normalise to GM");
        expectEquals (normaliseDrumNoteToGM (22), gm::closedHat);
        expectEquals (normaliseDrumNoteToGM (26), gm::openHat);
        expectEquals (normaliseDrumNoteToGM (36), gm::kick);
        expectEquals (normaliseDrumNoteToGM (58), gm::floorTom);
        {
            // every note the GMD library produces must have a drum lane, or remapping would pass it through
            for (int n : { 36, 37, 38, 42, 44, 46, 41, 45, 48, 49, 51, 53 })
            {
                Lane lane {};
                expect (laneForInternalNote (n, lane), "GM note " + juce::String (n) + " has a lane");
            }
        }

        beginTest ("export at host tempo keeps notes on the bar grid");
        Pattern p;
        p.lengthBeats = 8.0;   // 2 bars
        p.channel = 10;
        for (int i = 0; i < 8; ++i)
        {
            p.events.push_back ({ (double) i, true, 36, 100 });
            p.events.push_back ({ i + 0.125, false, 36, 0 });
        }
        p.events.push_back ({ 7.5, true, 42, 90 });
        p.events.push_back ({ 0.1, false, 42, 0 });   // wraps past the loop end
        p.sortEvents();

        auto mf = MidiExporter::render (p, 85.0, "test");
        juce::MemoryOutputStream mos;
        expect (mf.writeTo (mos, 1));

        juce::MemoryInputStream mis (mos.getData(), mos.getDataSize(), false);
        juce::MidiFile back;
        expect (back.readFrom (mis));
        expectEquals ((int) back.getTimeFormat(), 480);

        double tempo = 0.0; int ons = 0; double maxTick = 0.0; bool onGrid = true;
        for (auto* e : *back.getTrack (0))
        {
            const auto& m = e->message;
            if (m.isTempoMetaEvent()) tempo = 60.0 / m.getTempoSecondsPerQuarterNote();
            if (m.isNoteOn())
            {
                ++ons;
                if (m.getNoteNumber() == 36 && std::fmod (m.getTimeStamp(), 480.0) > 1.0e-9) onGrid = false;
            }
            if (m.isNoteOnOrOff()) maxTick = std::max (maxTick, m.getTimeStamp());
        }
        expectWithinAbsoluteError (tempo, 85.0, 0.01);
        expectEquals (ons, 9);
        expect (onGrid, "kicks on quarter notes");
        expect (maxTick <= 8.0 * 480.0, "nothing past the 2-bar loop end");

        beginTest ("safe temp names");
        expectEquals (MidiExporter::safeFileName ("Funk groove1 - D1 #3", 85.2), juce::String ("Funk_groove1_-_D1_3_85bpm.mid"));
    }
};

class ImporterTests final : public juce::UnitTest
{
public:
    ImporterTests() : juce::UnitTest ("Importer", "GrooveVault") {}

    void runTest() override
    {
        beginTest ("csv + time signature parsing");
        auto row = Importer::parseCsvLine ("a,\"b,c\",d");
        expectEquals (row.size(), 3);
        expectEquals (row[1], juce::String ("b,c"));
        int n = 0, d = 0;
        Importer::parseTimeSig ("6-8", n, d);  expect (n == 6 && d == 8);
        Importer::parseTimeSig ("junk", n, d); expect (n == 4 && d == 4);

        for (auto [zipPath, pack, minItems] : { std::tuple { juce::String (GV_TEST_GMD_ZIP), Importer::Pack::GrooveMidiDataset, 1150 },
                                                std::tuple { juce::String (GV_TEST_MELODIC_ZIP), Importer::Pack::MelodicStarter, 1152 } })
        {
            beginTest ("installs bundled pack " + juce::File (zipPath).getFileName());
            juce::MemoryBlock zip;
            expect (juce::File (zipPath).loadFileAsData (zip));

            auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gv_test_" + juce::String (juce::Random::getSystemRandom().nextInt()));
            LibraryDB db;
            expect (db.open (tmp.getChildFile ("library.db")));
            {
                // Diagnostics for each step of the install, so a failure on another OS says where it broke.
                juce::MemoryInputStream ms (zip.getData(), zip.getSize(), false);
                juce::ZipFile zf (ms);
                const auto diag = tmp.getChildFile ("unzip_check");
                const auto r = zf.uncompressTo (diag, true);
                logMessage ("zip entries: " + juce::String (zf.getNumEntries()) + ", unzip: " + (r.wasOk() ? juce::String ("ok") : r.getErrorMessage()));
                const auto top = diag.getChildFile (pack == Importer::Pack::GrooveMidiDataset ? "groove" : "melodic");
                const auto csv = top.getChildFile ("info.csv");
                juce::StringArray lines;
                csv.readLines (lines);
                logMessage ("info.csv exists: " + juce::String (csv.existsAsFile() ? "yes" : "no") + ", lines: " + juce::String (lines.size())
                            + ", files unpacked: " + juce::String (top.getNumberOfChildFiles (juce::File::findFiles, "*")
                                                                  + (int) top.findChildFiles (juce::File::findFiles, true, "*.mid").size()));
                if (lines.size() > 1)
                {
                    const auto header = Importer::parseCsvLine (lines[0]);
                    const auto first = Importer::parseCsvLine (lines[1]);
                    const auto rel = first[header.indexOf ("midi_filename")];
                    logMessage ("first midi: " + rel + " -> exists: " + (top.getChildFile (rel).existsAsFile() ? "yes" : "no"));
                }
                diag.deleteRecursively();
            }

            const int added = Importer::installBundledPack (db, zip.getData(), zip.getSize(), tmp.getChildFile ("Packs"), pack, {});
            logMessage ("items added: " + juce::String (added));
            expect (added >= minItems);
            if (added <= 0)
            {
                db.close();
                tmp.deleteRecursively();
                continue;
            }

            auto items = db.loadAllItems();
            expectEquals ((int) items.size(), added);

            // Every item's MIDI loads into a non-empty loop of the right length.
            int empty = 0, checked = 0;
            for (size_t i = 0; i < items.size(); i += 37)
            {
                juce::FileInputStream in ((juce::File (items[i].path)));
                juce::MidiFile mf;
                expect (in.openedOk() && mf.readFrom (in));
                auto p = patternFromMidiFile (mf, items[i].startBeat, items[i].lengthBeats, pack == Importer::Pack::GrooveMidiDataset);
                if (p.events.empty()) ++empty;
                expectWithinAbsoluteError (p.lengthBeats, items[i].lengthBeats, 1e-9);
                ++checked;
            }
            expectEquals (empty, 0);
            logMessage ("patterns checked: " + juce::String (checked));

            if (pack == Importer::Pack::GrooveMidiDataset)
            {
                beginTest ("pattern search over the whole GMD");
                GrooveSearch gs;
                std::vector<juce::String> paths;
                for (auto& it : items) if (it.bars <= 8.0) paths.push_back (it.path);
                auto t0 = juce::Time::getMillisecondCounterHiRes();
                gs.startIndexing (paths);
                while (! gs.collectIfReady()) juce::Thread::sleep (20);
                logMessage ("index built in " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms");

                GrooveQuery q;   // kick 1 and the "and" of 3, snare 2 and 4, 8th hats
                for (int s : { 0, 10 })    q.set ((int) SearchLane::Kick, s, true);
                for (int s : { 4, 12 })    q.set ((int) SearchLane::Snare, s, true);
                for (int s = 0; s < 16; s += 2) q.set ((int) SearchLane::HiHat, s, true);

                std::vector<const LibraryItem*> cands;
                for (auto& it : items) cands.push_back (&it);
                t0 = juce::Time::getMillisecondCounterHiRes();
                auto res = gs.search (q, cands, true, 120.0);
                logMessage ("search took " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms, "
                            + juce::String ((int) res.size()) + " results");
                expect (res.size() >= 20);
                for (size_t i = 0; i < std::min<size_t> (5, res.size()); ++i)
                    logMessage ("  " + juce::String (res[i].score, 2) + " " + feelName (res[i].feel) + "  " + res[i].item->name);
                expect (! res.empty() && res.front().score > 0.8f);

                GrooveQuery half;   // half-time feel: kick on 1, snare on 3
                half.set ((int) SearchLane::Kick, 0, true);
                half.set ((int) SearchLane::Snare, 8, true);
                for (int s = 0; s < 16; s += 2) half.set ((int) SearchLane::HiHat, s, true);
                auto hres = gs.search (half, cands, true, 140.0);
                int halfFeel = 0;
                for (auto& r : hres) if (r.feel == Feel::Half) ++halfFeel;
                logMessage ("half-time query: " + juce::String ((int) hres.size()) + " results, " + juce::String (halfFeel) + " at half-time");
                expect (halfFeel > 0);
            }

            if (pack == Importer::Pack::GrooveMidiDataset)
            {
                beginTest ("audio to MIDI on 40 GMD loops played on the built-in kit");
                std::array<double, 3> sum {}, sumAuto {};
                int n = 0, tempoOk = 0;
                juce::Random rnd (7);
                for (int tries = 0; tries < 400 && n < 40; ++tries)
                {
                    const auto& it = items[(size_t) rnd.nextInt ((int) items.size())];
                    if (it.bars != 2 || it.timeSigNum != 4 || it.kind != "beat") continue;
                    juce::FileInputStream in ((juce::File (it.path)));
                    juce::MidiFile mf;
                    if (! in.openedOk() || ! mf.readFrom (in)) continue;
                    auto truth = patternFromMidiFile (mf, it.startBeat, it.lengthBeats, true);
                    const auto audio = renderLoop (truth, it.bpm, 44100.0);

                    AudioToMidi::Settings st;
                    st.bpm = it.bpm;
                    st.beatOneAtFirstHit = false;   // GMD slices are cut on the bar line, often with a rest first
                    const auto f1 = classF1 (truth, AudioToMidi::transcribe (audio, 44100.0, st).toPattern());
                    st.bpm = 0.0;
                    const auto autoRes = AudioToMidi::transcribe (audio, 44100.0, st);
                    if (std::abs (autoRes.bpm - it.bpm) < 1.5) ++tempoOk;
                    const auto f1a = classF1 (truth, autoRes.toPattern());
                    for (int c = 0; c < 3; ++c) { sum[(size_t) c] += f1[(size_t) c]; sumAuto[(size_t) c] += f1a[(size_t) c]; }
                    ++n;
                }
                logMessage ("loops: " + juce::String (n) + "  F1 kick/snare/hat (tempo given): "
                            + juce::String (sum[0] / n, 2) + " / " + juce::String (sum[1] / n, 2) + " / " + juce::String (sum[2] / n, 2)
                            + "   (tempo detected): " + juce::String (sumAuto[0] / n, 2) + " / " + juce::String (sumAuto[1] / n, 2)
                            + " / " + juce::String (sumAuto[2] / n, 2) + "   tempo right: " + juce::String (tempoOk) + "/" + juce::String (n));
                expect (n >= 30);
                expect (sum[0] / n > 0.85 && sum[1] / n > 0.75 && sum[2] / n > 0.75);
                expect (tempoOk >= n * 3 / 4);
            }

            db.setFavourite (items[0].id, true);
            expect (db.loadAllItems()[0].favourite);

            db.close();
            tmp.deleteRecursively();
        }
    }
};

class DrumMapTests final : public juce::UnitTest
{
public:
    DrumMapTests() : juce::UnitTest ("Drum maps + converter", "GrooveVault") {}

    void runTest() override
    {
        beginTest ("note names (Ableton: C1 = 36, C3 = 60)");
        expectEquals (parseNoteToken ("36"), 36);
        expectEquals (parseNoteToken ("C1"), 36);
        expectEquals (parseNoteToken ("C3"), 60);
        expectEquals (parseNoteToken ("F#1"), 42);
        expectEquals (parseNoteToken ("Db2"), 49);
        expectEquals (parseNoteToken ("C-2"), 0);
        expectEquals (parseNoteToken ("Kick"), -1);
        expectEquals (noteName (36), juce::String ("C1 (36)"));

        beginTest ("guessing drums from names");
        auto guess = [this] (const char* text, Lane want)
        {
            Lane l {};
            const bool ok = guessLaneFromText (text, l);
            expect (ok && l == want, juce::String (text) + " -> " + (ok ? laneName (l) : juce::String ("nothing")));
        };
        guess ("Kick In", Lane::Kick);
        guess ("BD", Lane::Kick);
        guess ("Snare Rimshot", Lane::SnareRim);
        guess ("Snare Center", Lane::Snare);
        guess ("Sidestick", Lane::SideStick);
        guess ("HH Tip Closed", Lane::HatClosed);
        guess ("Hi-Hat Pedal", Lane::HatPedal);
        guess ("Hihat Open 3", Lane::HatOpen);
        guess ("Hi Hat Half Open", Lane::HatHalf);
        guess ("Tom 1", Lane::Tom1);
        guess ("Rack Tom 2", Lane::Tom2);
        guess ("Floor Tom", Lane::Tom3);
        guess ("Floor Tom 2", Lane::Tom4);
        guess ("Crash Right", Lane::Crash2);
        guess ("Crash 1 Edge", Lane::Crash1);
        guess ("Ride Bell", Lane::RideBell);
        guess ("China", Lane::China);
        Lane l {};
        expect (! guessLaneFromText ("Vibraslap", l));

        beginTest ("text note list import");
        DrumMap m;
        juce::String err;
        const char* text = "# my kit\n36 Kick\nSnare=38\n40, Snare Rimshot\nC#1 Side Stick\n42 HH Closed\n"
                           "21 HH Closed Tip\n46 HH Open\n44 HH Pedal\n48 Tom 1\n41 Floor Tom 2\n49 Crash Left\n57 Crash Right\n"
                           "51 Ride\n53 Ride Bell\n99 Vibraslap\n";
        expect (parseDrumMapText (text, "Test Kit", m, err));
        expectEquals (m.outputNote (Lane::Kick), 36);
        expectEquals (m.outputNote (Lane::SideStick), 37);
        expectEquals ((int) m[Lane::HatClosed].size(), 2);
        expectEquals (m.outputNote (Lane::HatHalf), 46);   // falls back to open hat
        expectEquals (m.outputNote (Lane::Tom3), 41);      // Tom 3 missing -> Tom 4
        expect (err.contains ("1 entries"), err);
        Lane back {};
        expect (m.laneForNote (21, back) && back == Lane::HatClosed);

        beginTest ("gvmap round trip");
        const auto json = juce::JSON::toString (m.toJson());
        DrumMap m2;
        expect (DrumMap::fromJson (juce::JSON::parse (json), m2));
        expectEquals (m2.name, juce::String ("Test Kit"));
        for (int i = 0; i < numLanes; ++i)
            expect (m2[(Lane) i] == m[(Lane) i]);

        beginTest ("Cubase .drm import");
        auto drmFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gv_test.drm");
        drmFile.replaceWithText (R"(<?xml version="1.0" encoding="utf-8"?>
<DrumMap>
   <string name="Name" value="Cubase Kit" wide="true"/>
   <list name="Map" type="list">
      <item><int name="INote" value="36"/><int name="ONote" value="24"/><string name="Name" value="Kick" wide="true"/></item>
      <item><int name="INote" value="38"/><int name="ONote" value="26"/><string name="Name" value="Snare" wide="true"/></item>
      <item><int name="INote" value="42"/><int name="ONote" value="30"/><string name="Name" value="Closed Hi-Hat" wide="true"/></item>
   </list>
</DrumMap>)");
        DrumMap cub;
        expect (loadDrumMapFile (drmFile, cub, err), err);
        expectEquals (cub.name, juce::String ("Cubase Kit"));
        expectEquals (cub.outputNote (Lane::Kick), 24);
        expectEquals (cub.outputNote (Lane::HatClosed), 30);
        drmFile.deleteFile();

        beginTest ("output table: library GM -> target map");
        const auto table = m.buildOutputTable();
        expectEquals (table[36], 36);
        expectEquals (table[41], 41);
        expectEquals (table[45], 48);   // Tom 2 missing -> Tom 1 (48)
        expectEquals (table[34], 46);   // internal half-open hat -> open hat
        expectEquals (table[100], 100); // non-drum notes pass through

        beginTest ("convert a clip from one kit's notes to another's");
        // Source clip written for "Test Kit": kick 36, hat 21 (closed tip), snare 40 (rimshot), note 99 (unknown)
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::tempoMetaEvent (60000000 / 90), 0);
        int t = 0;
        for (int bar = 0; bar < 2; ++bar)
            for (int beat = 0; beat < 4; ++beat, t += 480)
            {
                seq.addEvent (juce::MidiMessage::noteOn (1, beat % 2 == 0 ? 36 : 40, (juce::uint8) 100), t);
                seq.addEvent (juce::MidiMessage::noteOff (1, beat % 2 == 0 ? 36 : 40), t + 100);
                seq.addEvent (juce::MidiMessage::noteOn (1, 21, (juce::uint8) 80), t);
                seq.addEvent (juce::MidiMessage::noteOff (1, 21), t + 100);
            }
        seq.addEvent (juce::MidiMessage::noteOn (1, 99, (juce::uint8) 80), 240);
        seq.addEvent (juce::MidiMessage::noteOff (1, 99), 300);
        seq.updateMatchedPairs();
        juce::MidiFile clip;
        clip.setTicksPerQuarterNote (480);
        clip.addTrack (seq);

        ClipConverter conv;
        expect (conv.loadFromMidi (clip, "clip", err), err);
        expectWithinAbsoluteError (conv.getBpm(), 90.0, 0.01);
        expectEquals (conv.getBars(), 2);
        expectEquals ((int) conv.getNotes().size(), 4);
        conv.autoAssign (m);
        expectEquals (conv.getAssignment (21), (int) Lane::HatClosed);
        expectEquals (conv.getAssignment (40), (int) Lane::SnareRim);
        expectEquals (conv.getAssignment (99), ClipConverter::ignore);
        conv.setAssignment (40, (int) Lane::Snare);   // user changes rimshot -> snare

        // Target: a made-up VST layout
        DrumMap target;
        target.name = "Target";
        target[Lane::Kick] = { 24 };
        target[Lane::Snare] = { 26 };
        target[Lane::HatClosed] = { 30 };
        const auto tt = target.buildOutputTable();

        auto p = conv.buildPattern();
        expect (p != nullptr);
        auto out = MidiExporter::render (*p, 120.0, "x", &tt);
        std::map<int, int> counts;
        for (auto* e : *out.getTrack (0))
            if (e->message.isNoteOn()) ++counts[e->message.getNoteNumber()];
        expectEquals (counts[24], 4);
        expectEquals (counts[26], 4);
        expectEquals (counts[30], 8);
        expectEquals ((int) counts.size(), 3);   // note 99 dropped, nothing else leaks

        beginTest ("assignments persist");
        ClipConverter c2;
        expect (c2.loadFromMidi (clip, "clip", err));
        c2.assignmentsFromString (conv.assignmentsToString());
        expectEquals (c2.getAssignment (40), (int) Lane::Snare);
    }
};

class SearchTests final : public juce::UnitTest
{
public:
    SearchTests() : juce::UnitTest ("Pattern search + feel", "GrooveVault") {}

    static juce::File writeClip (const juce::File& dir, const juce::String& name, int bars,
                                 std::initializer_list<std::pair<int, std::vector<double>>> perBar)
    {
        juce::MidiMessageSequence seq;
        for (int b = 0; b < bars; ++b)
            for (auto& [note, beats] : perBar)
                for (double beat : beats)
                {
                    const double t = (b * 4.0 + beat) * 480.0;
                    seq.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) 100), t);
                    seq.addEvent (juce::MidiMessage::noteOff (10, note), t + 60.0);
                }
        seq.updateMatchedPairs();
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (480);
        mf.addTrack (seq);
        auto f = dir.getChildFile (name + ".mid");
        juce::FileOutputStream out (f);
        out.setPosition (0); out.truncate();
        mf.writeTo (out);
        return f;
    }

    void runTest() override
    {
        beginTest ("half-time stretches, double-time squeezes and fills the bar");
        {
            auto p = quarterNotes (36, 4.0);
            applyFeel (*p, Feel::Half);
            expectWithinAbsoluteError (p->lengthBeats, 8.0, 1e-9);
            std::vector<double> ons;
            for (auto& e : p->events) if (e.isNoteOn) ons.push_back (e.beat);
            expect (ons == std::vector<double> ({ 0.0, 2.0, 4.0, 6.0 }));

            auto d = quarterNotes (36, 4.0);
            applyFeel (*d, Feel::Double);
            expectWithinAbsoluteError (d->lengthBeats, 4.0, 1e-9);   // 2 beats, repeated to a full bar
            ons.clear();
            for (auto& e : d->events) if (e.isNoteOn) ons.push_back (e.beat);
            expect (ons == std::vector<double> ({ 0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5 }));

            auto two = quarterNotes (36, 8.0);
            applyFeel (*two, Feel::Double);
            expectWithinAbsoluteError (two->lengthBeats, 4.0, 1e-9);
        }

        beginTest ("query grid: quantise, round trip");
        {
            Pattern p;
            p.events = { { 0.02, true, 36, 100 }, { 0.98, true, 38, 100 }, { 3.97, true, 36, 90 }, { 2.0, true, 56, 90 } };
            auto q = GrooveQuery::fromPattern (p, 1);
            expect (q.get ((int) SearchLane::Kick, 0));
            expect (q.get ((int) SearchLane::Snare, 4));
            expect (q.get ((int) SearchLane::Kick, 0));   // 3.97 is just before the loop point
            expectEquals (q.numHits(), 2);                 // cowbell isn't searched
            auto r = GrooveQuery::fromString (q.toString());
            expect (r.steps == q.steps && r.bars == q.bars);
        }

        beginTest ("finds straight, half-time and double-time matches");
        {
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gv_search_" + juce::String (juce::Random::getSystemRandom().nextInt()));
            dir.createDirectory();
            const std::vector<double> eighths { 0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5 };
            auto rock = writeClip (dir, "rock", 2, { { 36, { 0, 2 } }, { 38, { 1, 3 } }, { 42, eighths } });
            auto halfT = writeClip (dir, "half", 2, { { 36, { 0 } }, { 38, { 2 } }, { 42, eighths } });
            auto busy = writeClip (dir, "busy", 2, { { 36, { 0, 0.75, 1.5, 2.25, 3 } }, { 38, { 0.5, 2.5 } } });

            std::vector<LibraryItem> items (3);
            const juce::File files[] = { rock, halfT, busy };
            for (int i = 0; i < 3; ++i)
            {
                items[(size_t) i].id = i + 1;
                items[(size_t) i].name = files[i].getFileNameWithoutExtension();
                items[(size_t) i].path = files[i].getFullPathName();
                items[(size_t) i].bars = 2; items[(size_t) i].lengthBeats = 8; items[(size_t) i].bpm = 100;
            }
            std::vector<const LibraryItem*> cands { &items[0], &items[1], &items[2] };
            GrooveSearch gs;

            auto top = [&] (const GrooveQuery& q, bool halfDouble)
            {
                auto r = gs.search (q, cands, halfDouble, 100.0);
                return r.empty() ? SearchResult {} : r.front();
            };

            GrooveQuery q;   // the rock beat
            q.set (0, 0, true); q.set (0, 8, true); q.set (1, 4, true); q.set (1, 12, true);
            auto r = top (q, true);
            expect (r.item == &items[0] && r.feel == Feel::Normal && r.score > 0.9f);

            GrooveQuery dbl;   // rock at double time: kick every beat, snare on every "and"
            for (int s : { 0, 4, 8, 12 })  dbl.set (0, s, true);
            for (int s : { 2, 6, 10, 14 }) dbl.set (1, s, true);
            r = top (dbl, true);
            expect (r.item == &items[0] && r.feel == Feel::Double);
            r = top (dbl, false);
            expect (r.item == nullptr || r.feel == Feel::Normal);

            GrooveQuery hq;   // kick on 1, snare on 3 = the half-time groove, or rock played half-time
            hq.set (0, 0, true); hq.set (1, 8, true);
            auto all = gs.search (hq, cands, true, 100.0);
            bool sawHalfRock = false, sawStraightHalf = false;
            for (auto& x : all)
            {
                if (x.item == &items[0] && x.feel == Feel::Half) sawHalfRock = true;
                if (x.item == &items[1] && x.feel == Feel::Normal) sawStraightHalf = true;
            }
            expect (sawHalfRock && sawStraightHalf);
            expect (all.front().item == &items[1]);   // the straight reading wins a tie

            dir.deleteRecursively();
        }
    }
};

class AudioToMidiTests final : public juce::UnitTest
{
public:
    AudioToMidiTests() : juce::UnitTest ("Audio to MIDI", "GrooveVault") {}

    void runTest() override
    {
        // A plain rock beat, 2 bars at 100 BPM: kick 1, 3, 3-and; snare 2, 4; 8th hats; open hat on the last "and".
        Pattern truth;
        truth.lengthBeats = 8.0;
        for (int bar = 0; bar < 2; ++bar)
        {
            const double o = bar * 4.0;
            for (double k : { 0.0, 2.0, 2.5 }) truth.events.push_back ({ o + k, true, 36, 110 });
            for (double sn : { 1.0, 3.0 })     truth.events.push_back ({ o + sn, true, 38, 115 });
            for (int h = 0; h < 8; ++h)
                truth.events.push_back ({ o + h * 0.5, true, (bar == 1 && h == 7) ? 46 : 42, h % 2 ? 70 : 95 });
        }
        truth.sortEvents();

        for (double sr : { 44100.0, 48000.0 })
        {
            beginTest ("rock beat at 100 BPM, " + juce::String ((int) sr) + " Hz");
            const auto audio = renderLoop (truth, 100.0, sr);
            const auto r = AudioToMidi::transcribe (audio, sr, {});
            logMessage (r.summary());
            expect (r.bpmDetected);
            expectWithinAbsoluteError (r.bpm, 100.0, 1.0);
            expectEquals (r.bars, 2);
            const auto f1 = classF1 (truth, r.toPattern());
            logMessage ("F1 kick " + juce::String (f1[0], 2) + "  snare " + juce::String (f1[1], 2) + "  hat " + juce::String (f1[2], 2));
            expect (f1[0] > 0.9f && f1[1] > 0.9f && f1[2] > 0.85f);
        }

        beginTest ("given tempo, MIDI file comes out a whole loop");
        {
            AudioToMidi::Settings st;
            st.bpm = 100.0;
            const auto r = AudioToMidi::transcribe (renderLoop (truth, 100.0, 44100.0), 44100.0, st);
            expect (! r.bpmDetected);
            const auto mf = r.toMidiFile();
            ClipConverter c;
            juce::String err;
            expect (c.loadFromMidi (mf, "loop", err), err);
            expectEquals (c.getBars(), 2);
            expectWithinAbsoluteError (c.getBpm(), 100.0, 0.01);
        }

        beginTest ("silence gives no hits");
        {
            juce::AudioBuffer<float> quiet (1, 44100);
            quiet.clear();
            expect (AudioToMidi::transcribe (quiet, 44100.0, {}).hits.empty());
        }
    }
};

static AudioToMidiTests audioToMidiTests;
static SearchTests searchTests;
static DrumMapTests drumMapTests;
static RecommenderTests recommenderTests;
static PlayerTests playerTests;
static KitTests kitTests;
static ExportTests exportTests;
static ImporterTests importerTests;

// Print test progress to the console (JUCE's default logger goes to the debugger on Windows).
struct StdoutLogger final : juce::Logger
{
    void logMessage (const juce::String& m) override { std::cout << m << std::endl; }
};

int main()
{
    StdoutLogger logger;
    juce::Logger::setCurrentLogger (&logger);

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("GrooveVault");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;
    juce::Logger::setCurrentLogger (nullptr);
    return failures == 0 ? 0 : 1;
}
