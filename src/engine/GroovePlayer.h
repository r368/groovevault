#pragma once

#include "Pattern.h"
#include <array>
#include <atomic>
#include <memory>

namespace gv
{
    // What the host told us this block (or what the standalone app fakes).
    struct TransportInfo
    {
        bool   hasHost       = false;
        bool   hostPlaying   = false;
        double ppq           = 0.0;
        double lastBarStart  = 0.0;
        double bpm           = 120.0;
        int    timeSigNum    = 4;
        int    timeSigDen    = 4;
    };

    // Plays a looping Pattern locked to a ppq timeline.
    //
    // Threading: setPattern() and collectGarbage() are called on the message
    // thread; process() is called on the audio thread. Patterns are handed over
    // through a lock-free FIFO and handed back the same way for deletion, so
    // the audio thread never allocates, frees or locks.
    class GroovePlayer
    {
    public:
        GroovePlayer();
        ~GroovePlayer();

        // ---- message thread ----
        void setPattern (std::unique_ptr<Pattern> newPattern);
        void clearPattern();
        void collectGarbage();

        // ---- settings (any thread) ----
        std::atomic<bool>   followHost      { true };   // play along when the DAW plays
        std::atomic<bool>   auditioning     { false };  // internal clock when the DAW is stopped
        std::atomic<bool>   switchInstantly { false };  // else switch on the next bar
        std::atomic<bool>   useHostTempo    { true };   // internal clock uses host BPM if known
        std::atomic<double> manualBpm       { 120.0 };

        // ---- read-outs for the UI ----
        std::atomic<bool>   isRunning       { false };
        std::atomic<double> loopPosition    { 0.0 };    // 0..1 through the current loop
        std::atomic<double> effectiveBpm    { 120.0 };

        // ---- audio thread ----
        void prepare (double sampleRate);
        // Appends the groove's MIDI for this block to `out`.
        void process (const TransportInfo& transport, int numSamples, juce::MidiBuffer& out);

    private:
        static constexpr int fifoSize = 32;

        struct PtrFifo
        {
            juce::AbstractFifo fifo { fifoSize };
            std::array<Pattern*, fifoSize> slots {};
            bool push (Pattern* p);
            bool pop (Pattern*& out);
        };

        void renderRange (const Pattern& p, double ppqFrom, double ppqTo, double blockStartPpq,
                          double samplesPerBeat, int numSamples, juce::MidiBuffer& out);
        void releaseHeldNotes (int sampleOffset, juce::MidiBuffer& out);
        void retire (Pattern* p);
        void switchTo (Pattern* p, int sampleOffset, juce::MidiBuffer& out);

        PtrFifo incoming, retired;
        Pattern* current = nullptr;   // audio thread only
        Pattern* queued  = nullptr;   // audio thread only
        Pattern* overflowRetired = nullptr; // last-resort slot if the retire FIFO is full

        double sampleRate = 44100.0;
        bool   wasRunning = false, wasHostPlaying = false, hasQueued = false;
        double internalPpq = 0.0;
        double expectedNextPpq = -1.0;
        int    heldChannel = 10;
        std::array<bool, 128> held {};
    };
}
