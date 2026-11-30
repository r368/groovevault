// GrooveVault Harmony unit tests: chord detection, naming, feels, voicings, patterns,
// MIDI clip export, the shared link bus and the chord history.
// Run: build/harmony/HarmonyTests_artefacts/<Config>/HarmonyTests

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "../src/theory/Patterns.h"
#include "../src/theory/ChordTracker.h"
#include "../src/bus/HarmonyBus.h"
#include "../src/ClipWriter.h"
#include "../src/theory/Guide.h"
#include <iostream>
#include <set>

using namespace hm;

namespace
{
    Chord chord (const std::string& name)
    {
        auto c = parseChord (name);
        if (! c) { std::cerr << "test setup: can't parse " << name << "\n"; return {}; }
        return *c;
    }

    std::string detectName (std::vector<int> notes)
    {
        const auto d = detectChord (notes);
        return d.chord.name (keyPrefersFlats (d.chord.rootPc, d.chord.el.hasMinorThird()));
    }
}

class DetectionTests final : public juce::UnitTest
{
public:
    DetectionTests() : UnitTest ("Chord detection", "Harmony") {}

    void runTest() override
    {
        beginTest ("Triads and sevenths");
        expectEquals (juce::String (detectName ({ 60, 64, 67 })), juce::String ("C"));
        expectEquals (juce::String (detectName ({ 60, 63, 67 })), juce::String ("Cm"));
        expectEquals (juce::String (detectName ({ 60, 64, 67, 71 })), juce::String ("Cmaj7"));
        expectEquals (juce::String (detectName ({ 60, 64, 67, 70 })), juce::String ("C7"));
        expectEquals (juce::String (detectName ({ 57, 60, 64, 67 })), juce::String ("Am7"));
        expectEquals (juce::String (detectName ({ 59, 62, 65, 68 })), juce::String ("Bdim7"));
        expectEquals (juce::String (detectName ({ 60, 63, 66, 70 })), juce::String ("Cm7b5"));
        expectEquals (juce::String (detectName ({ 60, 65, 67 })), juce::String ("Csus4"));
        expectEquals (juce::String (detectName ({ 60, 62, 67 })), juce::String ("Csus2"));
        expectEquals (juce::String (detectName ({ 48, 55 })), juce::String ("C5"));
        expectEquals (juce::String (detectName ({ 60, 64, 68 })), juce::String ("Caug"));

        beginTest ("Extensions from other instruments are folded in");
        expectEquals (juce::String (detectName ({ 48, 60, 64, 67, 71, 74 })), juce::String ("Cmaj9"));
        expectEquals (juce::String (detectName ({ 48, 60, 64, 67, 74 })), juce::String ("Cadd9"));
        expectEquals (juce::String (detectName ({ 48, 64, 70, 75 })), juce::String ("C7(#9)"));
        expectEquals (juce::String (detectName ({ 38, 60, 65, 67, 69, 76 })), juce::String ("Dm11"));
        expectEquals (juce::String (detectName ({ 36, 64, 70, 74, 69 })), juce::String ("C13"));

        beginTest ("The bass note decides inversions");
        expectEquals (juce::String (detectName ({ 43, 60, 64, 67 })), juce::String ("C/G"));
        expectEquals (juce::String (detectName ({ 40, 60, 67 })), juce::String ("C/E"));
        expectEquals (juce::String (detectName ({ 52, 55, 59, 62 })), juce::String ("Em7"));
        expectEquals (juce::String (detectName ({ 55, 64, 67, 71, 74 })), juce::String ("G6"));

        beginTest ("Single note and silence");
        auto d = detectChord (std::vector<int> { 62 });
        expect (d.singleNote && d.chord.valid && d.chord.rootPc == 2);
        expect (! detectChord (std::vector<int> {}).chord.valid);

        beginTest ("Notes outside the chord are reported");
        d = detectChord (std::vector<int> { 48, 52, 55, 61 });   // C E G + Db: a clash, not a chord tone
        expect (d.chord.valid);
        expect (d.extras != 0 || d.chord.mask() == d.heard);
    }
};

class NamingTests final : public juce::UnitTest
{
public:
    NamingTests() : UnitTest ("Chord naming", "Harmony") {}

    void runTest() override
    {
        beginTest ("Every valid chord name parses back to the same chord");
        int checked = 0;
        for (int t = 0; t <= (int) Triad::Power; ++t)
         for (int s = 0; s <= (int) Seventh::Dim7; ++s)
          for (int n = 0; n <= (int) Ninth::Sharp; ++n)
           for (int e = 0; e <= (int) Eleventh::Sharp; ++e)
            for (int h = 0; h <= (int) Thirteenth::Flat; ++h)
            {
                Elements el;
                el.triad = (Triad) t; el.seventh = (Seventh) s; el.ninth = (Ninth) n;
                el.eleventh = (Eleventh) e; el.thirteenth = (Thirteenth) h;
                if (! el.isValid()) continue;
                for (int root : { 0, 3, 6, 10 })
                {
                    Chord c; c.valid = true; c.rootPc = root; c.el = el;
                    auto back = parseChord (c.name (keyPrefersFlats (root, el.hasMinorThird())));
                    expect (back.has_value(), "unparsable: " + c.name());
                    if (back) expect (back->mask() == c.mask(), "round trip changed notes: " + c.name());
                    ++checked;
                }
            }
        expectGreaterThan (checked, 200);

        beginTest ("Common spellings");
        expectEquals (juce::String (chord ("F#m7b5").name()), juce::String ("F#m7b5"));
        expectEquals (juce::String (chord ("Bbmaj9/D").name (true)), juce::String ("Bbmaj9/D"));
        expect (chord ("Cmaj7").mask() == chord ("CM7").mask());
        expect (chord ("C7#9").mask() == chord ("C7(#9)").mask());
        expectEquals (juce::String (chord ("G7(b9)").name()), juce::String ("G7(b9)"));

        beginTest ("Degree labels");
        expectEquals (juce::String (degreeLabel (10, chord ("C7").el)), juce::String ("b7"));
        expectEquals (juce::String (degreeLabel (3, chord ("Cm").el)), juce::String ("b3"));
        expectEquals (juce::String (degreeLabel (3, chord ("C7").el)), juce::String ("#9"));
        expectEquals (juce::String (degreeLabel (6, chord ("Cdim").el)), juce::String ("b5"));
        expectEquals (juce::String (noteName (60)), juce::String ("C3"));   // Ableton's naming
    }
};

class FeelTests final : public juce::UnitTest
{
public:
    FeelTests() : UnitTest ("Feels and builder", "Harmony") {}

    void runTest() override
    {
        beginTest ("Every feel's chords, ingredients and patterns exist");
        expectEquals ((int) feelLibrary().size(), 10);
        for (const auto& f : feelLibrary())
        {
            expectGreaterOrEqual ((int) f.variations.size(), 5);
            for (const auto& v : f.variations)
                expect (parseSuffix (v.suffix).has_value(), f.name + ": unknown chord " + v.suffix);
            for (const auto& ing : f.ingredients)
            {
                bool found = false;
                for (const auto& o : elementOptions()) found |= o.label == ing.option;
                expect (found, f.name + ": unknown ingredient " + ing.option);
            }
            expect (findPattern (f.guitarPattern, Family::Guitar) != nullptr, f.name + ": guitar pattern");
            expect (findPattern (f.bassPattern, Family::Bass) != nullptr, f.name + ": bass pattern");
            expect (findPattern (f.keysPattern, Family::Keys) != nullptr, f.name + ": keys pattern");
            expectEquals ((int) variationsFor (f, chord ("A")).size(), (int) f.variations.size());
        }

        beginTest ("Variations keep the played root");
        for (auto& c : variationsFor (feelLibrary()[1], chord ("Eb")))
            expectEquals (c.rootPc, 3);

        beginTest ("feelsOf tags chords");
        auto tags = feelsOf (chord ("Cmaj9"));
        expect (std::find (tags.begin(), tags.end(), 1) != tags.end());   // Dreamy

        beginTest ("Builder always produces a valid chord");
        juce::Random rnd (42);
        Elements e;
        const auto& opts = elementOptions();
        for (int i = 0; i < 3000; ++i)
        {
            const auto& o = opts[(size_t) rnd.nextInt ((int) opts.size())];
            e = applyOption (o, e);
            Elements probe = e; probe.bassInterval = 0;
            expect (probe.isValid(), "invalid after " + o.label);
            if (o.group != ElementGroup::Bass && optionFits (o, e)) expect (optionIsOn (o, e) || o.label.rfind ("No ", 0) == 0 || o.group == ElementGroup::Base,
                                                                         "option didn't stick: " + o.label);
        }

        beginTest ("Builder examples");
        auto find = [&] (const std::string& label) -> const ElementOption& { for (auto& o : opts) if (o.label == label) return o; return opts[0]; };
        Elements b;
        b = applyOption (find ("maj7"), b);
        b = applyOption (find ("9"), b);
        b = applyOption (find ("#11"), b);
        expectEquals (juce::String (b.suffix()), juce::String ("maj9(#11)"));
        b = applyOption (find ("Minor 3rd"), b);    // m(maj9) with #11 is not a thing: #11 drops
        Elements probe = b; probe.bassInterval = 0;
        expect (probe.isValid());
        b = applyOption (find ("3rd"), b);
        expectEquals (b.bassInterval, 3);
        b = applyOption (find ("13"), Elements {});
        expect (b.seventh == Seventh::Flat7);       // a 13 needs a 7th
    }
};

class VoicingTests final : public juce::UnitTest
{
public:
    VoicingTests() : UnitTest ("Voicings", "Harmony") {}

    void runTest() override
    {
        const char* names[] = { "C", "Cm", "G7", "Am7", "Fmaj7", "Dm9", "E7(#9)", "Bbmaj9", "F#m7b5", "C/E", "D/F#", "Ebmaj7(#11)",
                                "G13", "Asus4", "Bdim7", "C5", "Abm(maj7)", "Csus2", "E9sus4", "Db6/9" };

        beginTest ("Guitar shapes are playable and correct");
        for (auto inst : { Instrument::ElectricGuitar, Instrument::AcousticGuitar })
            for (auto* n : names)
            {
                const auto c = chord (n);
                const auto v = voiceChord (c, inst);
                expect (! v.notes.empty(), n);
                if (! v.isGuitar) continue;
                int lo = 99, hi = -1, sounding = 0, lowest = -1;
                for (int s = 0; s < 6; ++s)
                {
                    const int f = v.frets[(size_t) s];
                    if (f < 0) continue;
                    if (lowest < 0) lowest = s;
                    ++sounding;
                    if (f > 0) { lo = juce::jmin (lo, f); hi = juce::jmax (hi, f); }
                    expect (c.mask() & (1u << ((guitarTuning[(size_t) s] + f) % 12)) || (guitarTuning[(size_t) s] + f) % 12 == c.bassPc(),
                            juce::String (n) + ": wrong note on a string");
                }
                expect (hi < 0 || hi - lo <= 3, juce::String (n) + ": stretch too wide");
                expectGreaterOrEqual (sounding, 2);
                expectEquals ((guitarTuning[(size_t) lowest] + v.frets[(size_t) lowest]) % 12, c.bassPc(), juce::String (n) + ": bass note");
                // The 3rd must be there when the chord has one.
                if (c.el.triad == Triad::Major || c.el.triad == Triad::Minor)
                {
                    const int third = (c.rootPc + (c.el.triad == Triad::Major ? 4 : 3)) % 12;
                    bool has = false;
                    for (int note : v.notes) has |= note % 12 == third;
                    expect (has, juce::String (n) + ": missing 3rd");
                }
            }

        beginTest ("Open C on acoustic is the cowboy chord");
        const auto openC = voiceChord (chord ("C"), Instrument::AcousticGuitar);
        expect (openC.frets == std::array<int, 6> { -1, 3, 2, 0, 1, 0 });

        beginTest ("Keys, pad and bass ranges");
        for (auto* n : names)
        {
            const auto c = chord (n);
            const auto k = voiceChord (c, Instrument::Keys);
            expectEquals (k.notes.front() % 12, c.bassPc());
            expect (k.notes.front() >= 40 && k.notes.back() <= 84, juce::String (n) + ": keys range");
            for (int pc : c.pcs())
            {
                if (c.el.triad != Triad::Power && (pc - c.rootPc + 12) % 12 == 7 && c.pcs().size() > 6) continue;   // 5th may be dropped
                bool has = false;
                for (int note : k.notes) has |= note % 12 == pc;
                expect (has, juce::String (n) + ": keys voicing lost a chord tone");
            }
            for (auto sp : { Spread::Open, Spread::Wide })
            {
                const auto o = voiceChord (c, Instrument::Keys, sp);
                expectEquals (o.notes.front() % 12, c.bassPc());
                expect (std::is_sorted (o.notes.begin(), o.notes.end()));
            }
            const auto b = voiceChord (c, Instrument::Bass);
            expectEquals ((int) b.notes.size(), 1);
            expect (b.notes[0] >= 28 && b.notes[0] < 40, juce::String (n) + ": bass range");
            const auto up = voiceChord (c, Instrument::Keys, Spread::Close, 1);
            expectEquals (up.notes.front(), k.notes.front() + 12);
        }
    }
};

class PatternTests final : public juce::UnitTest
{
public:
    PatternTests() : UnitTest ("Arpeggios and rhythms", "Harmony") {}

    void runTest() override
    {
        beginTest ("Every pattern renders inside the clip");
        for (auto fam : { Family::Keys, Family::Guitar, Family::Bass })
        {
            const auto inst = fam == Family::Bass ? Instrument::Bass : fam == Family::Guitar ? Instrument::ElectricGuitar : Instrument::Keys;
            expectGreaterOrEqual ((int) patternsFor (fam).size(), 7);
            expect (juce::String (patternsFor (fam).front()->name) == "Block chord");
            for (const auto* p : patternsFor (fam))
                for (auto* n : { "C", "Am7", "G13", "C5", "F/A" })
                    for (double len : { 4.0, 8.0, 3.0 })
                    {
                        PatternContext ctx;
                        ctx.chord = chord (n);
                        ctx.instrument = inst;
                        ctx.lengthBeats = len;
                        ctx.beatsPerBar = len < 3.5 ? 3.0 : 4.0;
                        ctx.next = chord ("F");
                        const auto ev = renderPattern (*p, ctx);
                        expect (! ev.empty(), juce::String (p->name) + " on " + n);
                        for (const auto& e : ev)
                        {
                            expect (e.beat >= 0.0 && e.beat < len, juce::String (p->name) + ": event outside clip");
                            expect (e.beat + e.length <= len + 1e-6, juce::String (p->name) + ": note runs past the clip");
                            expect (e.note >= 0 && e.note < 128 && e.velocity >= 1 && e.velocity <= 127);
                            if (fam == Family::Bass) expect (e.note >= 26 && e.note <= 60, juce::String (p->name) + ": bass out of range");
                        }
                    }
        }

        beginTest ("Walking bass approaches the next chord by a half step");
        const auto* walk = findPattern ("Walking quarters", Family::Bass);
        expect (walk != nullptr);
        const auto ev = renderProgression (*walk, { { chord ("C"), 4 }, { chord ("Am"), 4 } }, Instrument::Bass, Spread::Close, 0, 4);
        expectEquals ((int) ev.size(), 8);
        expectEquals (ev[3].note + 1, ev[4].note);   // beat 4 leads into A
        expectEquals (ev[4].note % 12, 9);

        beginTest ("Strums are staggered low to high");
        PatternContext g;
        g.chord = chord ("G"); g.instrument = Instrument::AcousticGuitar; g.lengthBeats = 4;
        const auto strum = renderPattern (*findPattern ("Block chord", Family::Guitar), g);
        for (size_t i = 1; i < strum.size(); ++i)
        {
            expect (strum[i].beat > strum[i - 1].beat);
            expect (strum[i].note > strum[i - 1].note);
        }
    }
};

class ClipTests final : public juce::UnitTest
{
public:
    ClipTests() : UnitTest ("MIDI clip export", "Harmony") {}

    void runTest() override
    {
        beginTest ("Clip round trip");
        PatternContext ctx;
        ctx.chord = chord ("Dm9");
        ctx.instrument = Instrument::Keys;
        ctx.lengthBeats = 8;
        const auto ev = renderPattern (*findPattern ("Pulse 8ths", Family::Keys), ctx);
        const auto file = ClipWriter::writeTemp (ev, 8.0, 93.0, 4, 4, "Dm9 Keys Pulse 8ths / test");
        expect (file.existsAsFile());
        expect (file.getFileName().endsWith ("_93bpm.mid"));

        juce::FileInputStream in (file);
        juce::MidiFile mf;
        expect (mf.readFrom (in));
        expectEquals (mf.getNumTracks(), 1);
        int ons = 0;
        double lastOff = 0;
        auto* t = mf.getTrack (0);
        for (auto* e : *t)
        {
            if (e->message.isNoteOn()) ++ons;
            if (e->message.isNoteOff()) lastOff = juce::jmax (lastOff, e->message.getTimeStamp());
            if (e->message.isTempoMetaEvent()) expectWithinAbsoluteError (60.0 / e->message.getTempoSecondsPerQuarterNote(), 93.0, 0.01);
        }
        expectEquals (ons, (int) ev.size());
        expectLessOrEqual (lastOff, 8.0 * ClipWriter::ticksPerQuarter);
        file.deleteFile();
    }
};

class BusTests final : public juce::UnitTest
{
public:
    BusTests() : UnitTest ("Link bus", "Harmony") {}

    void runTest() override
    {
        const auto f = juce::File::createTempFile (".bin");
        {
            beginTest ("A Link's notes reach the analyzer");
            HarmonyBus writerA (f), writerB (f), reader (f);
            expect (writerA.isOpen() && writerB.isOpen() && reader.isOpen());
            const int a = writerA.claimSlot(), b = writerB.claimSlot();
            expect (a >= 0 && b >= 0 && a != b);
            writerA.setName (a, "Bass");
            writerA.setRole (a, SourceRole::Bass);
            writerB.setName (b, juce::String::fromUTF8 ("Keys \xc3\xa9 a very long track name that gets cut"));

            std::bitset<128> n1, n2;
            n1.set (36);
            n2.set (60); n2.set (64); n2.set (67); n2.set (127);
            writerA.publishNotes (a, n1);
            writerB.publishNotes (b, n2);

            auto src = reader.readSources();
            expectEquals (src.size(), 2);
            std::bitset<128> all;
            for (auto& s : src) all |= s.notes;
            expect (all == (n1 | n2));
            for (auto& s : src)
            {
                if (s.slot == a) { expectEquals (s.name, juce::String ("Bass")); expect (s.role == SourceRole::Bass); }
                if (s.slot == b) expect (s.name.startsWith ("Keys"));
            }
            expectEquals (detectName ({ 36, 60, 64, 67 }), std::string ("C"));

            beginTest ("Muted and departed Links are left out");
            writerA.setMuted (a, true);
            for (auto& s : reader.readSources()) if (s.slot == a) expect (s.muted);
            writerB.releaseSlot (b);
            expectEquals (reader.readSources().size(), 1);
            expectEquals (reader.readSources (-1).size(), 0);   // everything counts as stale
        }
        f.deleteFile();
    }
};

class TrackerTests final : public juce::UnitTest
{
public:
    TrackerTests() : UnitTest ("Chord history", "Harmony") {}

    void runTest() override
    {
        beginTest ("Changes are debounced and recorded in order");
        ChordTracker t;
        std::int64_t now = 1000;
        auto feed = [&] (std::vector<int> notes, int ms)
        {
            const auto d = detectChord (notes);
            for (int x = 0; x < ms; x += 33) { t.update (d, now, 0.0, false, 120.0); now += 33; }
        };
        feed ({ 60, 64, 67 }, 500);
        feed ({ 60, 64, 69 }, 40);          // a passing blip: too short to count
        feed ({ 57, 60, 64 }, 500);
        feed ({ 62 }, 300);                 // a single note doesn't make an entry
        feed ({ 53, 57, 60 }, 1000);
        feed ({}, 300);
        feed ({ 55, 59, 62, 65 }, 500);

        juce::StringArray names;
        for (auto& e : t.history()) names.add (e.chord.name());
        expectEquals (names.joinIntoString (" "), juce::String ("C Am F G7"));
        expectWithinAbsoluteError (t.history()[2].lengthBeats, 2.9, 0.3);   // F rang ~1.45 s (incl. the silence) at 120 BPM

        beginTest ("Song key guess");
        const auto key = guessKey (t.keyWeights());
        expect (key.valid);
        expect ((key.keyPc == 0 && ! key.minor) || (key.keyPc == 9 && key.minor));

        beginTest ("Scales for a chord");
        const auto sc = scalesForChord (chord ("Cm7"));
        expect (! sc.empty());
        expectEquals (juce::String (sc.front().label (true)), juce::String ("C Natural Minor (Aeolian)"));
        const auto dom = scalesForChord (chord ("G7"));
        expectEquals (juce::String (dom.front().label (false)), juce::String ("G Mixolydian"));
        const auto lyd = scalesForChord (chord ("Fmaj7(#11)"));
        expectEquals (juce::String (lyd.front().label (true)), juce::String ("F Lydian"));
        const auto homes = keysContaining (chord ("G"));
        expectEquals ((int) homes.size(), 3);
        expectEquals (homes.front().keyPc, 7);
    }
};


class GuideTests final : public juce::UnitTest
{
public:
    GuideTests() : juce::UnitTest ("Guide", "Harmony") {}

    static bool contains (const std::vector<Suggestion>& s, const std::string& name, size_t topN)
    {
        for (size_t i = 0; i < std::min (topN, s.size()); ++i)
            if (s[i].chord.name (false) == name || s[i].chord.name (true) == name) return true;
        return false;
    }

    static std::string dump (const std::vector<Suggestion>& s)
    {
        std::string r;
        for (auto& x : s) r += x.chord.name (true) + "(" + x.roman + ") ";
        return r;
    }

    void runTest() override
    {
        const Key C { 0, false }, Am { 9, true };
        beginTest ("Roman numerals");
        expectEquals (juce::String (romanNumeral (chord ("Bb"), C)), juce::String ("bVII"));
        expectEquals (juce::String (romanNumeral (chord ("Am7"), C)), juce::String ("vi7"));
        expectEquals (juce::String (romanNumeral (chord ("G7"), C)), juce::String ("V7"));
        expectEquals (juce::String (romanNumeral (chord ("E7"), C)), juce::String ("V7/vi"));
        expectEquals (juce::String (romanNumeral (chord ("Fm"), C)), juce::String ("iv"));
        expectEquals (juce::String (romanNumeral (chord ("Bdim"), C)), juce::String::fromUTF8 ("vii\xc2\xb0"));
        expectEquals (juce::String (romanNumeral (chord ("C"), Am)), juce::String ("III"));
        expectEquals (juce::String (romanNumeral (chord ("E7"), Am)), juce::String ("V7"));
        expectEquals (juce::String (Am.name()), juce::String ("A minor"));

        beginTest ("Function and tension");
        expect (functionOf (chord ("G7"), C) == Function::Dominant);
        expect (functionOf (chord ("F"), C) == Function::Predominant);
        expect (functionOf (chord ("Am"), C) == Function::Tonic);
        expect (tensionOf (chord ("C"), C) < tensionOf (chord ("F"), C));
        expect (tensionOf (chord ("F"), C) < tensionOf (chord ("G7"), C));
        expect (tensionOf (chord ("G7"), C) < tensionOf (chord ("G7(b9)"), C));
        expect (brightnessOf (chord ("D"), C) > brightnessOf (chord ("Fm"), C));

        beginTest ("Voice leading");
        expectEquals (sharedNotes (chord ("C"), chord ("Am")), 2);
        expectEquals (sharedNotes (chord ("C"), chord ("Em")), 2);
        expectEquals (voiceMotion (chord ("C"), chord ("Am")), 2);

        beginTest ("Suggestions follow the direction");
        GuideOptions o; o.sevenths = false;
        o.direction = Direction::Home;
        auto home = suggestNext (chord ("G7"), C, o);
        logMessage ("Home after G7: " + dump (home));
        expectEquals (juce::String (home.front().chord.name (false)), juce::String ("C"));

        o.direction = Direction::Natural;
        auto nat = suggestNext (chord ("F"), C, o);
        logMessage ("Natural after F: " + dump (nat));
        expect (contains (nat, "C", 4) && contains (nat, "G7", 4));
        for (auto& s : nat) expect (! s.why.empty());

        o.direction = Direction::Tension;
        auto ten = suggestNext (chord ("C"), C, o);
        logMessage ("Tension after C: " + dump (ten));
        expect (ten.front().tension > 0.5);

        o.direction = Direction::Darker;
        auto dark = suggestNext (chord ("C"), C, o);
        logMessage ("Darker after C: " + dump (dark));
        expect (dark.front().chord.el.hasMinorThird() || dark.front().kind == "Borrowed");

        o.direction = Direction::Lift;
        auto lift = suggestNext (chord ("Am"), C, o);
        logMessage ("Lift after Am: " + dump (lift));
        expect (lift.front().chord.el.triad == Triad::Major);

        o.direction = Direction::Smooth;
        auto sm = suggestNext (chord ("C"), C, o);
        logMessage ("Smooth after C: " + dump (sm));
        expect (sm.front().shared >= 2);

        o.direction = Direction::Surprise;
        auto sur = suggestNext (chord ("C"), C, o);
        logMessage ("Surprise after C: " + dump (sur));
        expect (sur.front().kind != "In key");

        o.allowColour = false; o.direction = Direction::Natural;
        for (auto& s : suggestNext (chord ("C"), C, o)) expectEquals (juce::String (s.kind), juce::String ("In key"));

        o.allowColour = true; o.direction = Direction::Natural;
        auto minor = suggestNext (chord ("E7"), Am, o);
        logMessage ("Natural after E7 in A minor: " + dump (minor));
        expectEquals (juce::String (minor.front().chord.name (false)), juce::String ("Am"));

        beginTest ("Smooth voice leading");
        {
            auto motion = [] (const std::vector<int>& a, const std::vector<int>& b)
            {
                int t = 0;
                for (size_t i = 1; i < b.size(); ++i)
                {
                    int best = 127;
                    for (size_t j = 1; j < a.size(); ++j) best = std::min (best, std::abs (b[i] - a[j]));
                    t += best;
                }
                return t;
            };
            int plain = 0, led = 0;
            std::vector<int> prevPlain, prevLed;
            for (auto* cname : { "C", "Am", "F", "G", "Em7", "Fmaj7", "Dm7", "G7", "C" })
            {
                const auto p = voiceChord (chord (cname), Instrument::Keys, Spread::Close, 0).notes;
                const auto l = voiceLed (chord (cname), Instrument::Keys, Spread::Close, 0, prevLed).notes;
                if (! prevPlain.empty()) { plain += motion (prevPlain, p); led += motion (prevLed, l); }
                // Same notes, just arranged differently.
                PcMask a = 0, b = 0;
                for (int n : p) a |= (PcMask) (1u << (n % 12));
                for (int n : l) b |= (PcMask) (1u << (n % 12));
                expect (a == b);
                expect (l.front() == p.front());   // bass unchanged
                juce::String row (cname); row << ": plain";
                for (int n : p) row << " " << n;
                row << " | led";
                for (int n : l) row << " " << n;
                logMessage (row);
                prevPlain = p; prevLed = l;
            }
            logMessage ("Right-hand motion plain " + juce::String (plain) + " vs voice-led " + juce::String (led));
            expect (led <= plain);
        }

        beginTest ("Key from the chords played");
        {
            std::array<double, 12> none {};
            auto keyOf = [&] (std::initializer_list<const char*> names)
            {
                std::vector<Chord> v;
                for (auto* n : names) v.push_back (chord (n));
                const auto g = guessKeyFromChords (v, none);
                return Key { g.keyPc, g.minor }.name();
            };
            // A long Cmaj9 has B and D in it (G major's notes) - the cadence G7 -> C still says C major.
            expectEquals (juce::String (keyOf ({ "C", "Am", "Fmaj9", "G7", "Cmaj9", "Am9" })), juce::String ("C major"));
            expectEquals (juce::String (keyOf ({ "Am", "F", "C", "G" })), juce::String ("C major"));   // vi-IV-I-V is still C
            expectEquals (juce::String (keyOf ({ "Am", "Dm", "E7", "Am" })), juce::String ("A minor"));
            expectEquals (juce::String (keyOf ({ "G", "D", "Em", "C" })), juce::String ("G major"));
            expectEquals (juce::String (keyOf ({ "Bb", "Eb", "F7", "Bb" })), juce::String ("Bb major"));
        }

        beginTest ("Key from guess");
        KeyGuess g; g.valid = true; g.keyPc = 7; g.confidence = 0.8;
        expect (keyFromGuess (g, chord ("C")) == Key { 7, false });
        g.confidence = 0.1;
        expect (keyFromGuess (g, chord ("Dm")) == Key { 2, true });
    }
};

static DetectionTests detectionTests;
static NamingTests namingTests;
static FeelTests feelTests;
static VoicingTests voicingTests;
static PatternTests patternTests;
static ClipTests clipTests;
static BusTests busTests;
static TrackerTests trackerTests;
static GuideTests guideTests;

int main()
{
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();
    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
