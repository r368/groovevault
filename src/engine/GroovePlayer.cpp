#include "GroovePlayer.h"
#include <cmath>

namespace gv
{
    // ------------------------------------------------------------------ FIFO
    bool GroovePlayer::PtrFifo::push (Pattern* p)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 < 1)
            return false;
        slots[(size_t) (n1 > 0 ? s1 : s2)] = p;
        fifo.finishedWrite (1);
        return true;
    }

    bool GroovePlayer::PtrFifo::pop (Pattern*& out)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (1, s1, n1, s2, n2);
        if (n1 + n2 < 1)
            return false;
        out = slots[(size_t) (n1 > 0 ? s1 : s2)];
        fifo.finishedRead (1);
        return true;
    }

    // ----------------------------------------------------------- lifecycle
    GroovePlayer::GroovePlayer() = default;

    GroovePlayer::~GroovePlayer()
    {
        // Audio has stopped by the time the processor is destroyed.
        Pattern* p = nullptr;
        while (incoming.pop (p)) delete p;
        while (retired.pop (p))  delete p;
        if (queued != current) delete queued;
        delete current;
    }

    void GroovePlayer::setPattern (std::unique_ptr<Pattern> newPattern)
    {
        if (newPattern == nullptr)
            return clearPattern();

        if (incoming.push (newPattern.get()))
            newPattern.release();
    }

    void GroovePlayer::clearPattern()
    {
        incoming.push (nullptr);
    }

    void GroovePlayer::collectGarbage()
    {
        Pattern* p = nullptr;
        while (retired.pop (p))
            delete p;
    }

    void GroovePlayer::prepare (double sr)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        expectedNextPpq = -1.0;
    }

    // --------------------------------------------------------- audio thread
    void GroovePlayer::retire (Pattern* p)
    {
        if (p == nullptr)
            return;
        if (! retired.push (p))
            jassertfalse; // retire FIFO full: UI isn't collecting. Leaks one pattern rather than freeing here.
    }

    void GroovePlayer::releaseHeldNotes (int sampleOffset, juce::MidiBuffer& out)
    {
        for (int n = 0; n < 128; ++n)
        {
            if (held[(size_t) n])
            {
                out.addEvent (juce::MidiMessage::noteOff (heldChannel, n), sampleOffset);
                held[(size_t) n] = false;
            }
        }
    }

    void GroovePlayer::switchTo (Pattern* p, int sampleOffset, juce::MidiBuffer& out)
    {
        releaseHeldNotes (sampleOffset, out);
        if (current != p)
            retire (current);
        current = p;
    }

    void GroovePlayer::renderRange (const Pattern& p, double ppqFrom, double ppqTo, double blockStartPpq,
                                    double samplesPerBeat, int numSamples, juce::MidiBuffer& out)
    {
        if (ppqTo <= ppqFrom || p.lengthBeats <= 0.0)
            return;

        const double L = p.lengthBeats;
        heldChannel = p.channel;

        for (const auto& e : p.events)
        {
            // Occurrence k of this event sits at e.beat + k * L on the timeline.
            // The same expression is used in every block so block edges split
            // occurrences exactly: [from, to) never double-triggers or drops.
            auto k = (long long) std::floor ((ppqFrom - e.beat) / L);
            for (;; ++k)
            {
                const double t = e.beat + (double) k * L;
                if (t >= ppqTo)
                    break;
                if (t < ppqFrom)
                    continue;

                const int offset = juce::jlimit (0, numSamples - 1,
                                                 (int) std::floor ((t - blockStartPpq) * samplesPerBeat));
                if (e.isNoteOn)
                {
                    if (held[(size_t) e.note])
                        out.addEvent (juce::MidiMessage::noteOff (p.channel, e.note), offset);
                    out.addEvent (juce::MidiMessage::noteOn (p.channel, e.note, (juce::uint8) e.velocity), offset);
                    held[(size_t) e.note] = true;
                }
                else if (held[(size_t) e.note])
                {
                    out.addEvent (juce::MidiMessage::noteOff (p.channel, e.note), offset);
                    held[(size_t) e.note] = false;
                }
            }
        }
    }

    void GroovePlayer::process (const TransportInfo& t, int numSamples, juce::MidiBuffer& out)
    {
        if (numSamples <= 0)
            return;

        // 1) Take any new pattern from the UI (keep only the newest).
        {
            Pattern* p = nullptr;
            while (incoming.pop (p))
            {
                if (hasQueued && queued != current)
                    retire (queued);
                queued = p;
                hasQueued = true;
            }
        }

        // 2) Work out which clock drives us.
        const bool hostRunning = t.hasHost && t.hostPlaying;
        if (hostRunning && ! wasHostPlaying)
            auditioning.store (false);          // the DAW takes over from the audition clock
        wasHostPlaying = hostRunning;

        const bool running = hostRunning ? followHost.load() : auditioning.load();

        double bpm = hostRunning ? t.bpm
                                 : ((useHostTempo.load() && t.hasHost) ? t.bpm : manualBpm.load());
        bpm = juce::jlimit (20.0, 400.0, bpm > 0.0 ? bpm : 120.0);
        effectiveBpm.store (bpm);

        const double samplesPerBeat = sampleRate * 60.0 / bpm;
        const double blockBeats     = numSamples / samplesPerBeat;

        if (! running)
        {
            if (wasRunning)
                releaseHeldNotes (0, out);
            wasRunning = false;
            isRunning.store (false);
            expectedNextPpq = -1.0;

            if (hasQueued) { switchTo (queued, 0, out); hasQueued = false; queued = nullptr; }
            return;
        }

        double start;
        if (hostRunning)
        {
            start = t.ppq;
            // Smooth over tiny host rounding; treat anything bigger as a jump/loop.
            if (expectedNextPpq >= 0.0 && std::abs (start - expectedNextPpq) < 1.0e-3)
                start = expectedNextPpq;
            else if (wasRunning)
                releaseHeldNotes (0, out);
        }
        else
        {
            if (! wasRunning)
                internalPpq = 0.0;
            start = internalPpq;
            internalPpq += blockBeats;
        }

        const double end = start + blockBeats;
        expectedNextPpq = end;
        wasRunning = true;
        isRunning.store (true);

        // 3) Pattern switch: instantly, or at the next bar line inside this block.
        if (hasQueued && (current == nullptr || switchInstantly.load()))
        {
            switchTo (queued, 0, out);
            hasQueued = false; queued = nullptr;
        }

        bool   switchInBlock = false;
        double splitAt = end;
        if (hasQueued)
        {
            const double barLen = 4.0 * juce::jmax (1, t.timeSigNum) / (double) juce::jmax (1, t.timeSigDen);
            const double base = hostRunning ? t.lastBarStart : 0.0;
            double boundary   = base + std::ceil ((start - base) / barLen - 1.0e-9) * barLen;
            if (boundary < start - 1.0e-9) boundary += barLen;

            if (boundary < end)
            {
                switchInBlock = true;
                splitAt = juce::jmax (start, boundary);
            }
        }

        if (current != nullptr)
            renderRange (*current, start, splitAt, start, samplesPerBeat, numSamples, out);

        if (switchInBlock)
        {
            const int offset = juce::jlimit (0, numSamples - 1, (int) std::floor ((splitAt - start) * samplesPerBeat));
            switchTo (queued, offset, out);
            hasQueued = false; queued = nullptr;

            if (current != nullptr)
                renderRange (*current, splitAt, end, start, samplesPerBeat, numSamples, out);
        }

        if (current != nullptr && current->lengthBeats > 0.0)
        {
            const double pos = std::fmod (end, current->lengthBeats);
            loopPosition.store (pos / current->lengthBeats);
        }
    }
}
