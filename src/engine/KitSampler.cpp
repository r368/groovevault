#include "KitSampler.h"
#include "DrumMap.h"
#include <cmath>

namespace gv
{
    namespace
    {
        constexpr float twoPi = juce::MathConstants<float>::twoPi;

        struct Synth
        {
            double sr;
            juce::Random rng { 1234 };   // fixed seed: the kit sounds the same every launch

            int len (double seconds) const { return (int) (seconds * sr); }
            float noise() { return rng.nextFloat() * 2.0f - 1.0f; }

            static float env (int i, double sr, double decaySeconds)
            {
                return (float) std::exp (-(double) i / (decaySeconds * sr));
            }

            // Short linear attack to avoid clicks.
            static float attack (int i, double sr, double seconds = 0.0008)
            {
                const double n = seconds * sr;
                return i < n ? (float) (i / n) : 1.0f;
            }

            void normalise (std::vector<float>& s, float peak)
            {
                float m = 0.0f;
                for (auto v : s) m = std::max (m, std::abs (v));
                if (m > 0.0f)
                    for (auto& v : s) v *= peak / m;
            }

            std::vector<float> kick()
            {
                std::vector<float> s ((size_t) len (0.55));
                double phase = 0.0;
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    const double tt = i / sr;
                    const double f = 48.0 + 110.0 * std::exp (-tt * 28.0);
                    phase += twoPi * f / sr;
                    const float body  = (float) std::sin (phase) * env (i, sr, 0.22);
                    const float click = noise() * env (i, sr, 0.003) * 0.35f;
                    s[(size_t) i] = std::tanh ((body + click) * 1.6f) * attack (i, sr);
                }
                normalise (s, 0.95f);
                return s;
            }

            std::vector<float> snare()
            {
                std::vector<float> s ((size_t) len (0.35));
                juce::IIRFilter bp; bp.setCoefficients (juce::IIRCoefficients::makeBandPass (sr, 4000.0, 0.7));
                double phase = 0.0;
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    const double tt = i / sr;
                    phase += twoPi * (175.0 + 60.0 * std::exp (-tt * 40.0)) / sr;
                    const float tone = (float) std::sin (phase) * env (i, sr, 0.06) * 0.7f;
                    const float n = bp.processSingleSampleRaw (noise()) * env (i, sr, 0.12) * 1.4f;
                    s[(size_t) i] = (tone + n) * attack (i, sr);
                }
                normalise (s, 0.9f);
                return s;
            }

            std::vector<float> rim()
            {
                std::vector<float> s ((size_t) len (0.08));
                juce::IIRFilter bp; bp.setCoefficients (juce::IIRCoefficients::makeBandPass (sr, 1700.0, 3.0));
                double phase = 0.0;
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    phase += twoPi * 820.0 / sr;
                    const float tone = (float) std::sin (phase) * env (i, sr, 0.012);
                    s[(size_t) i] = (tone + bp.processSingleSampleRaw (noise()) * env (i, sr, 0.01)) * attack (i, sr);
                }
                normalise (s, 0.7f);
                return s;
            }

            std::vector<float> clap()
            {
                std::vector<float> s ((size_t) len (0.3));
                juce::IIRFilter bp; bp.setCoefficients (juce::IIRCoefficients::makeBandPass (sr, 1200.0, 1.2));
                const int burst = len (0.011);
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    float e;
                    if (i < burst * 3) e = env (i % burst, sr, 0.004);
                    else               e = env (i - burst * 3, sr, 0.09);
                    s[(size_t) i] = bp.processSingleSampleRaw (noise()) * e;
                }
                normalise (s, 0.8f);
                return s;
            }

            // Metallic hat/cymbal source: six detuned square waves + noise, high-passed.
            std::vector<float> metal (double seconds, double decay, double hpHz, float noiseMix, double pitchMul = 1.0)
            {
                static const double ratios[] = { 2.0, 3.0, 4.16, 5.43, 6.79, 8.21 };
                std::vector<float> s ((size_t) len (seconds));
                juce::IIRFilter hp1, hp2;
                hp1.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, hpHz, 0.7));
                hp2.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, hpHz, 0.7));
                std::array<double, 6> ph {};
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    float sq = 0.0f;
                    for (size_t k = 0; k < 6; ++k)
                    {
                        ph[k] += 205.3 * ratios[k] * pitchMul / sr;
                        ph[k] -= std::floor (ph[k]);
                        sq += ph[k] < 0.5 ? 1.0f : -1.0f;
                    }
                    const float src = sq / 6.0f * (1.0f - noiseMix) + noise() * noiseMix;
                    s[(size_t) i] = hp2.processSingleSampleRaw (hp1.processSingleSampleRaw (src))
                                    * env (i, sr, decay) * attack (i, sr);
                }
                normalise (s, 0.6f);
                return s;
            }

            std::vector<float> tom (double baseHz)
            {
                std::vector<float> s ((size_t) len (0.6));
                double phase = 0.0;
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    const double tt = i / sr;
                    phase += twoPi * (baseHz * (1.0 + 0.6 * std::exp (-tt * 22.0))) / sr;
                    const float body = (float) std::sin (phase) * env (i, sr, 0.2);
                    s[(size_t) i] = (body + noise() * env (i, sr, 0.004) * 0.2f) * attack (i, sr);
                }
                normalise (s, 0.85f);
                return s;
            }

            std::vector<float> rideBell()
            {
                std::vector<float> s ((size_t) len (1.2));
                double p1 = 0, p2 = 0, p3 = 0;
                for (int i = 0; i < (int) s.size(); ++i)
                {
                    p1 += twoPi * 742.0 / sr; p2 += twoPi * 1131.0 / sr; p3 += twoPi * 2287.0 / sr;
                    s[(size_t) i] = (float) (std::sin (p1) + 0.6 * std::sin (p2) + 0.3 * std::sin (p3))
                                    * env (i, sr, 0.35) * attack (i, sr);
                }
                normalise (s, 0.45f);
                return s;
            }
        };
    }

    KitSampler::KitSampler()
    {
        for (int i = 0; i < numSounds; ++i)
        {
            padGain[(size_t) i].store (1.0f);
            padRate[(size_t) i].store (1.0f);
            padHit[(size_t) i].store (0.0f);
        }
    }

    int KitSampler::noteForSound (int s) noexcept
    {
        static const int notes[] = { 36, 38, 37, 39, 42, 44, 46, 45, 47, 50, 49, 51, 53 };
        return juce::isPositiveAndBelow (s, (int) numSounds) ? notes[s] : 36;
    }

    juce::String KitSampler::soundName (int s)
    {
        static const char* names[] = { "Kick", "Snare", "Rim", "Clap", "Closed hat", "Pedal hat", "Open hat",
                                       "Low tom", "Mid tom", "High tom", "Crash", "Ride", "Ride bell" };
        return juce::isPositiveAndBelow (s, (int) numSounds) ? names[s] : "";
    }

    void KitSampler::prepare (double sampleRate)
    {
        sr = sampleRate > 0.0 ? sampleRate : 44100.0;
        Synth s { sr };

        samples[Kick]      = s.kick();
        samples[Snare]     = s.snare();
        samples[Rim]       = s.rim();
        samples[Clap]      = s.clap();
        samples[ClosedHat] = s.metal (0.12, 0.025, 7000.0, 0.35f);
        samples[PedalHat]  = s.metal (0.15, 0.035, 6000.0, 0.25f);
        samples[OpenHat]   = s.metal (0.9,  0.28,  6500.0, 0.35f);
        samples[LowTom]    = s.tom (82.0);
        samples[MidTom]    = s.tom (118.0);
        samples[HighTom]   = s.tom (160.0);
        samples[Crash]     = s.metal (2.2,  0.7,   3500.0, 0.6f, 0.9);
        samples[Ride]      = s.metal (1.6,  0.5,   4500.0, 0.25f, 1.3);
        samples[RideBell]  = s.rideBell();

        pans = { 0.5f, 0.52f, 0.5f, 0.48f, 0.38f, 0.38f, 0.38f, 0.7f, 0.58f, 0.45f, 0.3f, 0.68f, 0.68f };

        for (auto& v : voices) v = {};
    }

    int KitSampler::soundForNote (int n) noexcept
    {
        switch (n)
        {
            case 35: case gm::kick:                         return Kick;
            case gm::snare: case gm::snare2:                return Snare;
            case gm::rim:                                   return Rim;
            case gm::clap:                                  return Clap;
            case gm::closedHat:                             return ClosedHat;
            case gm::pedalHat:                              return PedalHat;
            case gm::openHat: case 34: /* half-open */      return OpenHat;
            case gm::floorTom: case gm::lowTom:             return LowTom;
            case gm::midTom: case gm::midTom2:              return MidTom;
            case gm::highTom: case gm::highTom2:            return HighTom;
            case gm::crash: case gm::crash2:
            case gm::china: case gm::splash:                return Crash;
            case gm::ride: case gm::ride2:                  return Ride;
            case gm::rideBell: case gm::cowbell:            return RideBell;
            case gm::tambourine:                            return Rim;
            default:                                        return -1;
        }
    }

    void KitSampler::allNotesOff()
    {
        for (auto& v : voices)
            if (v.sound >= 0 && v.fadeOut < 0)
                v.fadeOut = (int) (0.02 * sr);
    }

    void KitSampler::trigger (int sound, float velocity)
    {
        // Hi-hat choke: closed/pedal hats cut a ringing open hat.
        if (sound == ClosedHat || sound == PedalHat)
            for (auto& v : voices)
                if (v.sound == OpenHat && v.fadeOut < 0)
                    v.fadeOut = (int) (0.02 * sr);

        auto& v = voices[(size_t) nextVoice];
        nextVoice = (nextVoice + 1) % (int) voices.size();
        v.sound = sound;
        v.pos = 0.0;
        v.rate = padRate[(size_t) sound].load();
        velocity *= padGain[(size_t) sound].load();
        padHit[(size_t) sound].store (juce::jmax (padHit[(size_t) sound].load(), velocity));
        v.gain = velocity * velocity;   // perceptual velocity curve
        v.pan = pans[(size_t) sound];
        v.fadeOut = -1;
    }

    void KitSampler::renderVoices (juce::AudioBuffer<float>& buffer, int start, int num)
    {
        const int chans = buffer.getNumChannels();
        auto* L = buffer.getWritePointer (0);
        auto* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
        const int fadeLen = juce::jmax (1, (int) (0.02 * sr));

        for (auto& v : voices)
        {
            if (v.sound < 0)
                continue;

            const auto& s = samples[(size_t) v.sound];
            const juce::AudioBuffer<float>* user = nullptr;
            if (blockSamples != nullptr && blockSamples->audio[(size_t) v.sound].getNumSamples() > 0)
                user = &blockSamples->audio[(size_t) v.sound];

            const int len = user != nullptr ? user->getNumSamples() : (int) s.size();
            const float* uL = user != nullptr ? user->getReadPointer (0) : nullptr;
            const float* uR = user != nullptr ? user->getReadPointer (juce::jmin (1, user->getNumChannels() - 1)) : nullptr;
            // Your samples play in stereo as they are; the built-in ones are panned around the kit.
            const float gl = masterGain * v.gain * (user != nullptr ? 1.0f : std::sqrt (1.0f - v.pan));
            const float gr = masterGain * v.gain * (user != nullptr ? 1.0f : std::sqrt (v.pan));

            for (int i = start; i < start + num; ++i)
            {
                const int i0 = (int) v.pos;
                if (i0 + 1 >= len || v.fadeOut == 0)
                {
                    v.sound = -1;
                    break;
                }

                const float fr = (float) (v.pos - i0);
                float xl, xr;
                if (user != nullptr)
                {
                    xl = uL[i0] + fr * (uL[i0 + 1] - uL[i0]);
                    xr = uR[i0] + fr * (uR[i0 + 1] - uR[i0]);
                }
                else
                {
                    xl = xr = s[(size_t) i0] + fr * (s[(size_t) i0 + 1] - s[(size_t) i0]);
                }
                v.pos += v.rate;

                if (v.fadeOut > 0)
                {
                    const float f = (float) --v.fadeOut / (float) fadeLen;
                    xl *= f; xr *= f;
                }

                if (R != nullptr) { L[i] += xl * gl; R[i] += xr * gr; }
                else              { L[i] += (xl * gl + xr * gr) * 0.5f; }
            }
        }
    }

    void KitSampler::render (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
    {
        if (buffer.getNumChannels() == 0)
            return;

        blockSamples = userSamples.load();
        samplesInUse.store (blockSamples);

        int pos = 0;
        const int total = buffer.getNumSamples();

        for (const auto meta : midi)
        {
            const int at = juce::jlimit (0, total, meta.samplePosition);
            if (at > pos)
            {
                renderVoices (buffer, pos, at - pos);
                pos = at;
            }

            const auto m = meta.getMessage();
            if (m.isNoteOn())
            {
                const int snd = soundForNote (m.getNoteNumber());
                if (snd >= 0)
                    trigger (snd, m.getFloatVelocity());
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff())
            {
                allNotesOff();
            }
        }

        if (pos < total)
            renderVoices (buffer, pos, total - pos);
    }
}
