#include "UserKit.h"
#include "DrumMap.h"
#include "../library/LibraryManager.h"

namespace gv
{
    UserKit::~UserKit()
    {
        sampler.setUserSamples (nullptr);   // the processor stops audio before destroying us
    }

    bool UserKit::isAudioFile (const juce::File& f)
    {
        return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
    }

    bool UserKit::loadPad (int pad, const juce::File& f, juce::String& error)
    {
        if (! juce::isPositiveAndBelow (pad, numPads)) return false;
        if (! formatsRegistered) { formats.registerBasicFormats(); formatsRegistered = true; }

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr)
        {
            error = "Couldn't read " + f.getFileName() + " (WAV, AIFF, FLAC, OGG or MP3).";
            return false;
        }

        const auto len = (int) juce::jmin ((juce::int64) (maxSeconds * reader->sampleRate), reader->lengthInSamples);
        juce::AudioBuffer<float> buf (2, juce::jmax (1, len));
        buf.clear();
        reader->read (&buf, 0, len, 0, true, true);   // mono files land on both channels

        auto& p = pads[(size_t) pad];
        p.file = f;
        p.source = std::move (buf);
        p.sourceRate = reader->sampleRate;
        if (name == "Built-in kit") name = "Custom kit";
        publish();
        return true;
    }

    void UserKit::clearPad (int pad)
    {
        if (! juce::isPositiveAndBelow (pad, numPads)) return;
        auto& p = pads[(size_t) pad];
        p.file = juce::File();
        p.source.setSize (0, 0);
        publish();
    }

    void UserKit::clearAll()
    {
        for (int i = 0; i < numPads; ++i)
        {
            pads[(size_t) i] = Pad();
            sampler.setPadGain (i, 1.0f);
            sampler.setPadTune (i, 0.0f);
        }
        name = "Built-in kit";
        publish();
    }

    void UserKit::setPadGain (int pad, float dB)
    {
        pads[(size_t) pad].gainDb = dB;
        sampler.setPadGain (pad, juce::Decibels::decibelsToGain (dB));
        ++generation;
    }

    void UserKit::setPadTune (int pad, float st)
    {
        pads[(size_t) pad].tune = st;
        sampler.setPadTune (pad, st);
        ++generation;
    }

    int UserKit::numLoaded() const
    {
        int n = 0;
        for (auto& p : pads) if (p.source.getNumSamples() > 0) ++n;
        return n;
    }

    int UserKit::guessPad (const juce::String& fileName)
    {
        Lane l;
        if (! guessLaneFromText (fileName, l))
            return -1;
        return KitSampler::soundForNote (internalNoteForLane (l));
    }

    int UserKit::autoAssign (const juce::Array<juce::File>& files, juce::StringArray& skipped)
    {
        int placed = 0;
        std::array<bool, numPads> used {};
        for (auto& f : files)
        {
            const int pad = guessPad (f.getFileNameWithoutExtension());
            if (pad < 0 || used[(size_t) pad]) { skipped.add (f.getFileName()); continue; }
            juce::String err;
            if (loadPad (pad, f, err)) { used[(size_t) pad] = true; ++placed; }
            else skipped.add (f.getFileName());
        }
        return placed;
    }

    void UserKit::publish()
    {
        // Resample each loaded pad to the engine rate and hand the new set over.
        auto set = std::make_unique<KitSampler::UserSamples>();
        const double sr = sampler.getSampleRate();
        for (int i = 0; i < numPads; ++i)
        {
            const auto& p = pads[(size_t) i];
            if (p.source.getNumSamples() == 0) continue;
            const double ratio = p.sourceRate / sr;
            const int outLen = juce::jmax (2, (int) std::floor (p.source.getNumSamples() / ratio));
            auto& out = set->audio[(size_t) i];
            out.setSize (2, outLen);
            for (int ch = 0; ch < 2; ++ch)
            {
                if (std::abs (ratio - 1.0) < 1.0e-9)
                    out.copyFrom (ch, 0, p.source, ch, 0, juce::jmin (outLen, p.source.getNumSamples()));
                else
                {
                    juce::LagrangeInterpolator interp;
                    interp.process (ratio, p.source.getReadPointer (ch), out.getWritePointer (ch), outLen,
                                    p.source.getNumSamples(), 0);
                }
            }
        }

        sampler.setUserSamples (set.get());
        if (current != nullptr) retired.push_back ({ std::move (current), juce::Time::getMillisecondCounter() });
        current = std::move (set);
        ++generation;
        collectGarbage();
    }

    void UserKit::rebuild() { publish(); }

    void UserKit::collectGarbage()
    {
        const auto* inUse = sampler.getSamplesInUse();
        // Old sets go unless the audio thread may still be reading one (it reads the pointer once per block).
        // A set retired under a second ago is kept too, so a block that read the pointer just before the
        // swap can't be caught between reading it and saying it uses it.
        const auto now = juce::Time::getMillisecondCounter();
        retired.erase (std::remove_if (retired.begin(), retired.end(),
                                       [inUse, now] (const Retired& r) { return r.set.get() != inUse && now - r.when > 1000; }),
                       retired.end());
    }

    std::vector<float> UserKit::thumbnail (int pad, int columns) const
    {
        std::vector<float> out;
        const auto& src = pads[(size_t) pad].source;
        if (src.getNumSamples() == 0 || columns <= 0) return out;
        out.resize ((size_t) columns, 0.0f);
        const int per = juce::jmax (1, src.getNumSamples() / columns);
        for (int c = 0; c < columns; ++c)
        {
            const int start = c * per;
            if (start >= src.getNumSamples()) break;
            const int n = juce::jmin (per, src.getNumSamples() - start);
            out[(size_t) c] = juce::jmax (src.getMagnitude (0, start, n), src.getMagnitude (1, start, n));
        }
        return out;
    }

    // ---------------------------------------------------------------- saving
    juce::var UserKit::toJson() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", name);
        juce::Array<juce::var> list;
        for (int i = 0; i < numPads; ++i)
        {
            const auto& p = pads[(size_t) i];
            if (p.file == juce::File() && std::abs (p.gainDb) < 0.01f && std::abs (p.tune) < 0.01f) continue;
            auto* po = new juce::DynamicObject();
            po->setProperty ("pad", KitSampler::soundName (i));
            po->setProperty ("file", p.file.getFullPathName());
            po->setProperty ("gainDb", p.gainDb);
            po->setProperty ("tune", p.tune);
            list.add (juce::var (po));
        }
        o->setProperty ("pads", list);
        return juce::var (o);
    }

    void UserKit::fromJson (const juce::var& v, juce::StringArray& missing)
    {
        for (int i = 0; i < numPads; ++i)
        {
            pads[(size_t) i] = Pad();
            sampler.setPadGain (i, 1.0f);
            sampler.setPadTune (i, 0.0f);
        }
        name = v.getProperty ("name", "My kit").toString();
        if (auto* arr = v.getProperty ("pads", {}).getArray())
        {
            for (auto& pv : *arr)
            {
                int pad = -1;
                for (int i = 0; i < numPads; ++i)
                    if (KitSampler::soundName (i) == pv.getProperty ("pad", "").toString()) pad = i;
                if (pad < 0) continue;

                const juce::File f (pv.getProperty ("file", "").toString());
                if (f != juce::File())
                {
                    if (! f.existsAsFile()) missing.add (f.getFileName());
                    else
                    {
                        // Load without publishing each pad separately.
                        if (! formatsRegistered) { formats.registerBasicFormats(); formatsRegistered = true; }
                        if (std::unique_ptr<juce::AudioFormatReader> r { formats.createReaderFor (f) })
                        {
                            const auto len = (int) juce::jmin ((juce::int64) (maxSeconds * r->sampleRate), r->lengthInSamples);
                            auto& p = pads[(size_t) pad];
                            p.source.setSize (2, juce::jmax (1, len));
                            p.source.clear();
                            r->read (&p.source, 0, len, 0, true, true);
                            p.sourceRate = r->sampleRate;
                            p.file = f;
                        }
                        else missing.add (f.getFileName());
                    }
                }
                setPadGain (pad, (float) (double) pv.getProperty ("gainDb", 0.0));
                setPadTune (pad, (float) (double) pv.getProperty ("tune", 0.0));
            }
        }
        publish();
    }

    juce::File UserKit::getFolder()
    {
        return LibraryManager::getRootDir().getChildFile ("Kits");
    }

    bool UserKit::saveAs (const juce::String& kitName)
    {
        name = kitName.trim().isEmpty() ? juce::String ("My kit") : kitName.trim();
        getFolder().createDirectory();
        const auto f = getFolder().getChildFile (juce::File::createLegalFileName (name) + ".gvkit");
        ++generation;
        return f.replaceWithText (juce::JSON::toString (toJson()));
    }

    bool UserKit::loadKitFile (const juce::File& f, juce::StringArray& missing)
    {
        const auto v = juce::JSON::parse (f);
        if (! v.isObject()) return false;
        fromJson (v, missing);
        return true;
    }
}
