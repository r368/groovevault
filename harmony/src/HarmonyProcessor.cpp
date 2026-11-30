#include "HarmonyProcessor.h"
#include <iterator>
#include "HarmonyEditor.h"
#include "ClipWriter.h"

namespace hm
{
    namespace
    {
        const juce::uint32 sourcePalette[] = { 0xffff6b6b, 0xff4dabf7, 0xff51cf66, 0xfffcc419, 0xffcc5de8,
                                               0xffff922b, 0xff22b8cf, 0xfff06595, 0xff94d82d, 0xff845ef7 };

        [[maybe_unused]] juce::XmlElement* chordToXml (juce::XmlElement& parent, const juce::String& tag, const Chord& c)
        {
            auto* x = parent.createNewChildElement (tag);
            x->setAttribute ("valid", c.valid);
            x->setAttribute ("root", c.rootPc);
            x->setAttribute ("triad", (int) c.el.triad);
            x->setAttribute ("seventh", (int) c.el.seventh);
            x->setAttribute ("ninth", (int) c.el.ninth);
            x->setAttribute ("eleventh", (int) c.el.eleventh);
            x->setAttribute ("thirteenth", (int) c.el.thirteenth);
            x->setAttribute ("bass", c.el.bassInterval);
            return x;
        }

        [[maybe_unused]] Chord chordFromXml (const juce::XmlElement* x)
        {
            Chord c;
            if (x == nullptr) return c;
            c.valid = x->getBoolAttribute ("valid");
            c.rootPc = wrapPc (x->getIntAttribute ("root"));
            c.el.triad = (Triad) juce::jlimit (0, (int) Triad::Power, x->getIntAttribute ("triad"));
            c.el.seventh = (Seventh) juce::jlimit (0, (int) Seventh::Dim7, x->getIntAttribute ("seventh"));
            c.el.ninth = (Ninth) juce::jlimit (0, (int) Ninth::Sharp, x->getIntAttribute ("ninth"));
            c.el.eleventh = (Eleventh) juce::jlimit (0, (int) Eleventh::Sharp, x->getIntAttribute ("eleventh"));
            c.el.thirteenth = (Thirteenth) juce::jlimit (0, (int) Thirteenth::Flat, x->getIntAttribute ("thirteenth"));
            c.el.bassInterval = juce::jlimit (0, 11, x->getIntAttribute ("bass"));
            if (! c.el.isValid()) c.el = {};
            return c;
        }
    }

    HarmonyProcessor::HarmonyProcessor()
        : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
       #if HM_LINK
        slot = bus.claimSlot();
        colour = sourcePalette[(size_t) juce::jmax (0, slot) % std::size (sourcePalette)];
        name = "Track " + juce::String (slot + 1);
        bus.setName (slot, name);
        bus.setColour (slot, colour);
        startTimerHz (4);
       #else
        ClipWriter::cleanOldTempFiles();
        startTimerHz (30);
       #endif
    }

    HarmonyProcessor::~HarmonyProcessor()
    {
        *alive = false;
        stopTimer();
       #if HM_LINK
        bus.releaseSlot (slot);
       #endif
    }

    bool HarmonyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
    {
        const auto out = layouts.getMainOutputChannelSet();
        return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
    }

    void HarmonyProcessor::prepareToPlay (double sr, int block)
    {
        sampleRate = sr;
        synth.prepare (sr, block);
    }

    std::bitset<128> HarmonyProcessor::ownNotes() const noexcept
    {
        std::bitset<128> b;
        const auto lo = ownLo.load(), hi = ownHi.load();
        for (int i = 0; i < 64; ++i)
        {
            if (lo & (1ull << i)) b.set ((size_t) i);
            if (hi & (1ull << i)) b.set ((size_t) i + 64);
        }
        return b;
    }

    void HarmonyProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
    {
        juce::ScopedNoDenormals noDenormals;
        audio.clear();

        if (auto* ph = getPlayHead())
        {
            if (auto pos = ph->getPosition())
            {
                hostInfo.hasHost = true;
                hostInfo.playing = pos->getIsPlaying();
                if (auto b = pos->getBpm()) hostInfo.bpm = *b;
                if (auto t = pos->getTimeSignature()) { hostInfo.num = t->numerator; hostInfo.den = t->denominator; }
                if (auto p = pos->getPpqPosition()) hostInfo.ppq = *p;
            }
        }

        for (const auto meta : midi)
            holder.handle (meta.getMessage());

        const auto now = holder.sounding();
        std::uint64_t lo = 0, hi = 0;
        for (int i = 0; i < 64; ++i)
        {
            if (now[(size_t) i]) lo |= (1ull << i);
            if (now[(size_t) i + 64]) hi |= (1ull << i);
        }
        ownLo.store (lo);
        ownHi.store (hi);

       #if HM_LINK
        // Link: share the notes, pass the MIDI through untouched, make no sound.
        bus.publishNotes (slot, now);   // every block: doubles as the heartbeat
       #else
        // Analyzer: the track's own MIDI is analysed, not passed on. MIDI out only carries previews.
        midi.clear();

        if (previewLock.tryEnter())
        {
            if (previewPending)
            {
                for (auto& e : active)
                    if (e.started && ! e.ended) midi.addEvent (juce::MidiMessage::noteOff (1, e.note), 0);
                std::swap (active, pendingActive);
                previewPending = false;
                previewPos = 0;
                synth.allNotesOff();
            }
            previewLock.exit();
        }

        const int n = audio.getNumSamples();
        juce::MidiBuffer synthMidi;
        if (! active.empty())
        {
            bool anyLeft = false;
            for (auto& e : active)
            {
                if (! e.started && e.onSample < previewPos + n)
                {
                    const int off = (int) juce::jmax ((juce::int64) 0, e.onSample - previewPos);
                    const auto m = juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel);
                    synthMidi.addEvent (m, off);
                    if (previewToMidi) midi.addEvent (m, off);
                    e.started = true;
                }
                if (e.started && ! e.ended && e.offSample < previewPos + n)
                {
                    const int off = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n - 1, e.offSample - previewPos);
                    const auto m = juce::MidiMessage::noteOff (1, e.note);
                    synthMidi.addEvent (m, off);
                    if (previewToMidi) midi.addEvent (m, off);
                    e.ended = true;
                }
                anyLeft |= ! e.ended;
            }
            previewPos += n;
            if (! anyLeft) active.clear();   // keeps its capacity: no deallocation on the audio thread
        }
        if (previewToSynth)
            synth.render (audio, synthMidi);   // also lets release tails ring out
       #endif
    }

    // ------------------------------------------------------------------ Link
    void HarmonyProcessor::setSourceName (const juce::String& n)
    {
        name = n.trim().substring (0, 31);
        if (name.isEmpty()) name = "Track " + juce::String (slot + 1);
        hostNamed = false;
        bus.setName (slot, name);
    }

    void HarmonyProcessor::setSourceRole (SourceRole r) { role = r; bus.setRole (slot, r); }
    void HarmonyProcessor::setSourceMuted (bool m)      { muted = m; bus.setMuted (slot, m); }

    void HarmonyProcessor::updateTrackProperties (const TrackProperties& p)
    {
       #if HM_LINK
        juce::MessageManager::callAsync ([this, isAlive = alive, p]
        {
            if (! *isAlive) return;
            if (p.name.has_value() && p.name->isNotEmpty() && (hostNamed || name.startsWith ("Track ")))
            {
                name = p.name->substring (0, 31);
                hostNamed = true;
                bus.setName (slot, name);
            }
            if (p.colour.has_value() && p.colour->getAlpha() > 0)
            {
                colour = p.colour->getARGB();
                bus.setColour (slot, colour);
            }
        });
       #else
        juce::ignoreUnused (p);
       #endif
    }

    // --------------------------------------------------------------- Analyzer
    void HarmonyProcessor::timerCallback()
    {
       #if HM_LINK
        // Keeps the source alive even when the DAW stops calling processBlock (idle track).
        bus.heartbeat (slot);
        if (slot < 0) slot = bus.claimSlot();   // bus was full earlier: try again
       #else
        analyse();
       #endif
    }

    void HarmonyProcessor::analyse()
    {
        juce::Array<LiveSource> next;

        if (settings.includeThisTrack)
        {
            LiveSource own;
            own.name = "This track";
            own.isThisTrack = true;
            own.colour = 0xffe3262f;
            own.notes = ownNotes();
            next.add (own);
        }

        for (const auto& s : bus.readSources())
        {
            LiveSource ls;
            ls.name = s.name;
            ls.role = s.role;
            ls.colour = s.colour != 0 ? s.colour : sourcePalette[(size_t) s.slot % std::size (sourcePalette)];
            ls.muted = s.muted;
            ls.notes = s.notes;
            next.add (ls);
        }

        std::bitset<128> all;
        for (const auto& s : next)
            if (! s.muted) all |= s.notes;

        bool changed = next.size() != sources.size();
        for (int i = 0; ! changed && i < next.size(); ++i)
            changed = next[i].notes != sources[i].notes || next[i].name != sources[i].name || next[i].muted != sources[i].muted
                   || next[i].role != sources[i].role;
        sources = std::move (next);

        detection = detectChord (all);
        if (detection.chord.valid) lastLive = detection.chord;

        const int before = chordTracker.version();
        chordTracker.update (detection, juce::Time::currentTimeMillis(), hostInfo.ppq.load(), hostInfo.playing.load(), hostInfo.bpm.load());
        if (changed || chordTracker.version() != before) ++uiVersion;

        previewToSynth = settings.previewSynth;
        previewToMidi = settings.previewMidiOut;
    }

    Chord HarmonyProcessor::focusChord() const
    {
        if (pinned.valid) return pinned;
        if (detection.chord.valid) return detection.chord;
        if (chordTracker.current().valid) return chordTracker.current();
        return lastLive;
    }

    juce::String& HarmonyProcessor::patternFor (Family f)
    {
        switch (f)
        {
            case Family::Bass:   return settings.bassPattern;
            case Family::Guitar: return settings.guitarPattern;
            case Family::Keys:   break;
        }
        return settings.keysPattern;
    }

    const PatternDef& HarmonyProcessor::currentPattern()
    {
        const auto fam = familyOf ((Instrument) settings.instrument);
        if (auto* p = findPattern (patternFor (fam).toStdString(), fam)) return *p;
        return *patternsFor (fam).front();
    }

    double HarmonyProcessor::beatsPerBar() const
    {
        return hostInfo.num.load() * 4.0 / juce::jmax (1, hostInfo.den.load());
    }

    std::vector<NoteEvent> HarmonyProcessor::eventsFor (const Chord& c, const PatternDef& p, double lengthBeats) const
    {
        PatternContext ctx;
        ctx.chord = c;
        ctx.instrument = (Instrument) settings.instrument;
        ctx.spread = (Spread) settings.spread;
        ctx.octaveShift = settings.octave;
        ctx.lengthBeats = lengthBeats;
        ctx.beatsPerBar = beatsPerBar();
        return renderPattern (p, ctx);
    }

    void HarmonyProcessor::preview (std::vector<NoteEvent> events, double lengthBeats)
    {
        const double bpm = juce::jmax (20.0, hostInfo.bpm.load());
        const double samplesPerBeat = sampleRate * 60.0 / bpm;
        std::vector<ActiveEvent> list;
        list.reserve (events.size());
        for (const auto& e : events)
        {
            if (e.beat >= lengthBeats) continue;
            ActiveEvent a;
            a.onSample = (juce::int64) (e.beat * samplesPerBeat) + 64;
            a.offSample = (juce::int64) (juce::jmin (lengthBeats, e.beat + e.length) * samplesPerBeat);
            a.offSample = juce::jmax (a.onSample + 32, a.offSample);
            a.note = e.note;
            a.vel = e.velocity;
            list.push_back (a);
        }
        const juce::SpinLock::ScopedLockType l (previewLock);
        pendingActive = std::move (list);
        previewPending = true;
    }

    void HarmonyProcessor::stopPreview()
    {
        preview ({}, 0.0);
    }

    // ------------------------------------------------------------------ state
    void HarmonyProcessor::getStateInformation (juce::MemoryBlock& dest)
    {
        juce::XmlElement x ("GrooveVaultHarmony");
        x.setAttribute ("version", 1);
       #if HM_LINK
        x.setAttribute ("name", name);
        x.setAttribute ("hostNamed", hostNamed);
        x.setAttribute ("role", (int) role);
        x.setAttribute ("muted", muted);
       #else
        auto& s = settings;
        x.setAttribute ("instrument", s.instrument);
        x.setAttribute ("spread", s.spread);
        x.setAttribute ("octave", s.octave);
        x.setAttribute ("bars", s.bars);
        x.setAttribute ("feel", s.feel);
        x.setAttribute ("tab", s.tab);
        x.setAttribute ("keysPattern", s.keysPattern);
        x.setAttribute ("guitarPattern", s.guitarPattern);
        x.setAttribute ("bassPattern", s.bassPattern);
        x.setAttribute ("includeThisTrack", s.includeThisTrack);
        x.setAttribute ("previewSynth", s.previewSynth);
        x.setAttribute ("previewMidiOut", s.previewMidiOut);
        x.setAttribute ("keyMode", s.keyMode);
        x.setAttribute ("direction", s.direction);
        x.setAttribute ("guideColour", s.guideColour);
        x.setAttribute ("guideSevenths", s.guideSevenths);
        x.setAttribute ("progRange", s.progRange);
        x.setAttribute ("progLength", s.progLength);
        Chord built; built.valid = true; built.el = s.built;
        chordToXml (x, "Built", built);
        chordToXml (x, "Pinned", pinned);
        auto* h = x.createNewChildElement ("History");
        for (const auto& e : chordTracker.history())
        {
            auto* c = chordToXml (*h, "Chord", e.chord);
            c->setAttribute ("startBeat", e.startBeat);
            c->setAttribute ("length", e.lengthBeats);
            c->setAttribute ("transport", e.fromTransport);
        }
       #endif
        copyXmlToBinary (x, dest);
    }

    void HarmonyProcessor::setStateInformation (const void* data, int size)
    {
        auto x = getXmlFromBinary (data, size);
        if (x == nullptr || ! x->hasTagName ("GrooveVaultHarmony")) return;
       #if HM_LINK
        if (x->getBoolAttribute ("hostNamed")) { /* keep following the host's name */ }
        else setSourceName (x->getStringAttribute ("name", name));
        setSourceRole ((SourceRole) juce::jlimit (0, (int) SourceRole::Other, x->getIntAttribute ("role")));
        setSourceMuted (x->getBoolAttribute ("muted"));
       #else
        auto& s = settings;
        s.instrument = juce::jlimit (0, numInstruments - 1, x->getIntAttribute ("instrument", s.instrument));
        s.spread = juce::jlimit (0, 2, x->getIntAttribute ("spread", s.spread));
        s.octave = juce::jlimit (-2, 2, x->getIntAttribute ("octave", s.octave));
        s.bars = juce::jlimit (1, 16, x->getIntAttribute ("bars", s.bars));
        s.feel = juce::jlimit (0, (int) feelLibrary().size() - 1, x->getIntAttribute ("feel", s.feel));
        s.tab = x->getIntAttribute ("tab", s.tab);
        s.keysPattern = x->getStringAttribute ("keysPattern", s.keysPattern);
        s.guitarPattern = x->getStringAttribute ("guitarPattern", s.guitarPattern);
        s.bassPattern = x->getStringAttribute ("bassPattern", s.bassPattern);
        s.includeThisTrack = x->getBoolAttribute ("includeThisTrack", s.includeThisTrack);
        s.previewSynth = x->getBoolAttribute ("previewSynth", s.previewSynth);
        s.previewMidiOut = x->getBoolAttribute ("previewMidiOut", s.previewMidiOut);
        s.keyMode = juce::jlimit (-1, 23, x->getIntAttribute ("keyMode", s.keyMode));
        s.direction = juce::jlimit (0, (int) Direction::Count - 1, x->getIntAttribute ("direction", s.direction));
        s.guideColour = x->getBoolAttribute ("guideColour", s.guideColour);
        s.guideSevenths = x->getBoolAttribute ("guideSevenths", s.guideSevenths);
        s.progRange = juce::jlimit (0, 64, x->getIntAttribute ("progRange", s.progRange));
        s.progLength = juce::jlimit (1, 4, x->getIntAttribute ("progLength", s.progLength));
        s.built = chordFromXml (x->getChildByName ("Built")).el;
        pinned = chordFromXml (x->getChildByName ("Pinned"));

        std::vector<HistoryEntry> hist;
        if (auto* h = x->getChildByName ("History"))
            for (auto* c : h->getChildIterator())
            {
                HistoryEntry e;
                e.chord = chordFromXml (c);
                if (! e.chord.valid) continue;
                e.startBeat = c->getDoubleAttribute ("startBeat");
                e.lengthBeats = c->getDoubleAttribute ("length");
                e.fromTransport = c->getBoolAttribute ("transport");
                hist.push_back (e);
            }
        if (! hist.empty() && hist.back().lengthBeats <= 0.0) hist.back().lengthBeats = 4.0;
        chordTracker.restore (std::move (hist));
        ++uiVersion;
       #endif
    }

    juce::AudioProcessorEditor* HarmonyProcessor::createEditor()
    {
       #if HM_LINK
        return new LinkEditor (*this);
       #else
        return new HarmonyEditor (*this);
       #endif
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new hm::HarmonyProcessor();
}
