#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "KitSampler.h"
#include <memory>

namespace gv
{
    // Your own drum samples on the built-in kit's pads. Message thread only.
    // Holds the original audio per pad, builds an immutable KitSampler::UserSamples at the
    // engine's sample rate, hands it to the sampler and frees old sets once the audio
    // thread has moved on.
    class UserKit
    {
    public:
        static constexpr int numPads = KitSampler::numSounds;
        static constexpr double maxSeconds = 12.0;

        struct Pad
        {
            juce::File file;            // empty = built-in sound
            float gainDb = 0.0f;        // -24..+6
            float tune   = 0.0f;        // semitones, -12..+12
            juce::AudioBuffer<float> source;   // as loaded (stereo)
            double sourceRate = 44100.0;
        };

        explicit UserKit (KitSampler& s) : sampler (s) {}
        ~UserKit();

        static bool isAudioFile (const juce::File& f);
        static juce::String audioWildcard() { return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"; }

        // Loads a sample onto a pad. False (with a reason) if it can't be read.
        bool loadPad (int pad, const juce::File& f, juce::String& error);
        void clearPad (int pad);
        void clearAll();
        void setPadGain (int pad, float dB);
        void setPadTune (int pad, float semitones);
        const Pad& getPad (int pad) const { return pads[(size_t) pad]; }
        int numLoaded() const;

        // Assigns a set of files to pads by their names ("Kick 03.wav" -> Kick, "OH Crash" -> Crash).
        // Returns how many landed on a pad; names it couldn't place are listed in `skipped`.
        int autoAssign (const juce::Array<juce::File>& files, juce::StringArray& skipped);
        static int guessPad (const juce::String& fileName);   // -1 if unsure

        // Rebuild for a new engine sample rate (call after the sampler's prepare).
        void rebuild();
        void collectGarbage();

        juce::String name { "Built-in kit" };
        juce::var toJson() const;
        void fromJson (const juce::var& v, juce::StringArray& missing);
        static juce::File getFolder();                       // <library>/Kits
        bool saveAs (const juce::String& kitName);
        bool loadKitFile (const juce::File& f, juce::StringArray& missing);

        // Mini waveform for a pad (peak per column), empty when it plays the built-in sound.
        std::vector<float> thumbnail (int pad, int columns) const;

        int generation = 0;   // bumps on every change (UI refresh)

    private:
        void publish();

        KitSampler& sampler;
        std::array<Pad, numPads> pads;
        juce::AudioFormatManager formats;
        std::unique_ptr<KitSampler::UserSamples> current;
        struct Retired { std::unique_ptr<KitSampler::UserSamples> set; juce::uint32 when; };
        std::vector<Retired> retired;
        bool formatsRegistered = false;
    };
}
