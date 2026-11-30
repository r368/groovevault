#include "AudioExporter.h"
#include "MidiExporter.h"
#include <cmath>

namespace gv
{
    bool AudioExporter::renderToWav (const Pattern& pattern, double bpm, const KitSampler& liveKit,
                                     const juce::File& target, int repeats)
    {
        if (bpm <= 0.0 || pattern.lengthBeats <= 0.0)
            return false;

        const double sr = liveKit.getSampleRate() > 0.0 ? liveKit.getSampleRate() : 48000.0;
        KitSampler kit;
        kit.prepare (sr);
        kit.copySettingsFrom (liveKit);

        const double secPerBeat = 60.0 / bpm;
        const int loopLen = (int) std::lround (pattern.lengthBeats * repeats * secPerBeat * sr);
        const int tail = (int) (3.0 * sr);
        juce::AudioBuffer<float> buf (2, loopLen + tail);
        buf.clear();

        constexpr int block = 512;
        for (int pos = 0; pos < loopLen + tail; pos += block)
        {
            const int n = juce::jmin (block, loopLen + tail - pos);
            juce::MidiBuffer mb;
            for (int r = 0; r < repeats; ++r)
                for (auto& e : pattern.events)
                {
                    if (! e.isNoteOn) continue;
                    const int at = (int) std::lround ((e.beat + r * pattern.lengthBeats) * secPerBeat * sr);
                    if (at >= pos && at < pos + n && at < loopLen)
                        mb.addEvent (juce::MidiMessage::noteOn (10, e.note, (juce::uint8) juce::jlimit (1, 127, e.velocity)), at - pos);
                }
            juce::AudioBuffer<float> sub (buf.getArrayOfWritePointers(), 2, pos, n);
            kit.render (sub, mb);
        }

        // Wrap the tail onto the start so the loop is seamless.
        juce::AudioBuffer<float> out (2, loopLen);
        for (int ch = 0; ch < 2; ++ch)
        {
            out.copyFrom (ch, 0, buf, ch, 0, loopLen);
            for (int start = loopLen; start < loopLen + tail; start += loopLen)
                out.addFrom (ch, 0, buf, ch, start, juce::jmin (loopLen, loopLen + tail - start));
        }
        const float peak = out.getMagnitude (0, loopLen);
        if (peak > 0.98f) out.applyGain (0.98f / peak);

        target.getParentDirectory().createDirectory();
        target.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (target.createOutputStream());
        if (stream == nullptr) return false;
        auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sr)
                                                                              .withNumChannels (2)
                                                                              .withBitsPerSample (24));
        if (w == nullptr) return false;
        return w->writeFromAudioSampleBuffer (out, 0, loopLen);
    }

    juce::File AudioExporter::tempFileFor (const juce::String& name, double bpm)
    {
        return MidiExporter::tempFileFor (name, bpm).withFileExtension ("wav");
    }
}
