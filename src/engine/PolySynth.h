#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace gv
{
    // Built-in sound for the Melodic plugin: a simple 12-voice warm
    // saw + sub synth with a low-pass filter. Code-only, no samples.
    class PolySynth
    {
    public:
        PolySynth();
        void prepare (double sampleRate, int blockSize);
        // Adds into `buffer` (does not clear it). Real-time safe.
        void render (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);
        void allNotesOff();

    private:
        juce::Synthesiser synth;
    };
}
