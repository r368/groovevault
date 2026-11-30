#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

namespace gv
{
    // Built-in drum kit. Every sound is synthesised in code at prepare() time
    // (no third-party samples), then played back like a one-shot sampler.
    // Responds to GM drum notes on any channel.
    class KitSampler
    {
    public:
        enum Sound { Kick, Snare, Rim, Clap, ClosedHat, PedalHat, OpenHat,
                     LowTom, MidTom, HighTom, Crash, Ride, RideBell, numSounds };

        // Not real-time: allocates and synthesises. Call from prepareToPlay.
        void prepare (double sampleRate);

        // Real-time safe. Adds the kit's output into `buffer` (does not clear it).
        void render (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

        void allNotesOff();

        static int soundForNote (int gmNote) noexcept;   // -1 if not a drum note

        float masterGain = 0.8f;

    private:
        struct Voice
        {
            int   sound = -1;
            int   pos   = 0;
            float gain  = 0.0f;
            float pan   = 0.5f;
            int   fadeOut = -1;   // samples left in a choke fade, -1 = none
        };

        void trigger (int sound, float velocity);
        void renderVoices (juce::AudioBuffer<float>& buffer, int start, int num);

        double sr = 44100.0;
        std::array<std::vector<float>, numSounds> samples;
        std::array<float, numSounds> pans {};
        std::array<Voice, 32> voices {};
        int nextVoice = 0;
    };
}
