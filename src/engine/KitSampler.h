#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace gv
{
    // Built-in drum kit. Every sound is synthesised in code at prepare() time
    // (no third-party samples), then played back like a one-shot sampler.
    // Responds to GM drum notes on any channel.
    class KitSampler
    {
    public:
        KitSampler();
        enum Sound { Kick, Snare, Rim, Clap, ClosedHat, PedalHat, OpenHat,
                     LowTom, MidTom, HighTom, Crash, Ride, RideBell, numSounds };

        // Not real-time: allocates and synthesises. Call from prepareToPlay.
        void prepare (double sampleRate);

        // Real-time safe. Adds the kit's output into `buffer` (does not clear it).
        void render (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

        void allNotesOff();

        static int soundForNote (int gmNote) noexcept;   // -1 if not a drum note
        static int noteForSound (int sound) noexcept;    // the GM note that plays it
        static juce::String soundName (int sound);

        float masterGain = 0.8f;

        // Your own samples. A UserSamples set is immutable once handed over; empty slots use the
        // built-in sound. The owner keeps it alive until getSamplesInUse() no longer returns it.
        struct UserSamples
        {
            std::array<juce::AudioBuffer<float>, numSounds> audio;   // stereo, at the engine's sample rate
        };
        void setUserSamples (const UserSamples* s) noexcept   { userSamples.store (s); }
        const UserSamples* getSamplesInUse() const noexcept   { return samplesInUse.load(); }

        // Per-pad level and tuning (any thread).
        void setPadGain (int sound, float linear) noexcept    { padGain[(size_t) sound].store (linear); }
        void setPadTune (int sound, float semitones) noexcept { padRate[(size_t) sound].store (std::pow (2.0f, semitones / 12.0f)); }
        double getSampleRate() const noexcept                 { return sr; }

        // For offline rendering: same samples, levels and tuning as another (live) kit.
        void copySettingsFrom (const KitSampler& o) noexcept
        {
            userSamples.store (o.userSamples.load());
            for (size_t i = 0; i < (size_t) numSounds; ++i) { padGain[i].store (o.padGain[i].load()); padRate[i].store (o.padRate[i].load()); }
        }

        // Peak level per pad since the last call (for the pads' hit lights).
        float takePadPeak (int sound) noexcept                { return padHit[(size_t) sound].exchange (0.0f); }

    private:
        struct Voice
        {
            int    sound = -1;
            double pos   = 0.0;
            double rate  = 1.0;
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

        std::atomic<const UserSamples*> userSamples { nullptr }, samplesInUse { nullptr };
        const UserSamples* blockSamples = nullptr;
        std::array<std::atomic<float>, numSounds> padGain, padRate, padHit;

    };
}
