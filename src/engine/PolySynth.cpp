#include "PolySynth.h"
#include <cmath>

namespace gv
{
    namespace
    {
        struct AnySound final : juce::SynthesiserSound
        {
            bool appliesToNote (int) override    { return true; }
            bool appliesToChannel (int) override { return true; }
        };

        class WarmVoice final : public juce::SynthesiserVoice
        {
        public:
            bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<AnySound*> (s) != nullptr; }

            void setRate (double sr)
            {
                adsr.setSampleRate (sr);
                adsr.setParameters ({ 0.004f, 0.35f, 0.6f, 0.18f });
            }

            void startNote (int note, float velocity, juce::SynthesiserSound*, int) override
            {
                freq = juce::MidiMessage::getMidiNoteInHertz (note);
                gain = 0.12f * (0.3f + 0.7f * velocity);
                cutoffBase = 600.0 + 3500.0 * velocity;
                phase1 = phase2 = phaseSub = 0.0;
                lp1 = lp2 = 0.0f;
                adsr.noteOn();
            }

            void stopNote (float, bool allowTailOff) override
            {
                if (allowTailOff) adsr.noteOff();
                else { adsr.reset(); clearCurrentNote(); }
            }

            void pitchWheelMoved (int) override {}
            void controllerMoved (int, int) override {}

            void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
            {
                if (! isVoiceActive())
                    return;

                const double sr = getSampleRate();
                const double inc1 = freq / sr, inc2 = freq * 1.004 / sr, incSub = freq * 0.5 / sr;

                for (int i = start; i < start + num; ++i)
                {
                    const float e = adsr.getNextSample();
                    const float saw1 = (float) (2.0 * phase1 - 1.0);
                    const float saw2 = (float) (2.0 * phase2 - 1.0);
                    const float sub  = (float) std::sin (juce::MathConstants<double>::twoPi * phaseSub);
                    phase1 += inc1;   if (phase1 >= 1.0) phase1 -= 1.0;
                    phase2 += inc2;   if (phase2 >= 1.0) phase2 -= 1.0;
                    phaseSub += incSub; if (phaseSub >= 1.0) phaseSub -= 1.0;

                    // 2-pole low-pass whose cutoff follows the envelope.
                    const double fc = juce::jlimit (80.0, sr * 0.45, cutoffBase * (0.35 + 0.65 * e));
                    const float a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * fc / sr));
                    const float x = (saw1 + saw2) * 0.5f + sub * 0.6f;
                    lp1 += a * (x - lp1);
                    lp2 += a * (lp1 - lp2);

                    const float y = lp2 * gain * e;
                    for (int c = 0; c < out.getNumChannels(); ++c)
                        out.addSample (c, i, y);

                    if (! adsr.isActive())
                    {
                        clearCurrentNote();
                        break;
                    }
                }
            }

        private:
            juce::ADSR adsr;
            double freq = 440.0, phase1 = 0, phase2 = 0, phaseSub = 0, cutoffBase = 2000.0;
            float gain = 0.1f, lp1 = 0, lp2 = 0;
        };
    }

    PolySynth::PolySynth()
    {
        for (int i = 0; i < 12; ++i)
            synth.addVoice (new WarmVoice());
        synth.addSound (new AnySound());
    }

    void PolySynth::prepare (double sampleRate, int)
    {
        synth.setCurrentPlaybackSampleRate (sampleRate);
        for (int i = 0; i < synth.getNumVoices(); ++i)
            if (auto* v = dynamic_cast<WarmVoice*> (synth.getVoice (i)))
                v->setRate (sampleRate);
    }

    void PolySynth::render (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
    {
        synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());
    }

    void PolySynth::allNotesOff()
    {
        synth.allNotesOff (0, true);
    }
}
