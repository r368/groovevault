#pragma once

#include "../engine/KitSampler.h"
#include "../engine/Pattern.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace gv
{
    // Renders a groove through the kit (built-in sounds or your samples) to a WAV loop, for
    // dragging audio straight onto a track. Ringing tails wrap round to the start, so the
    // file loops cleanly. Message thread; not real-time.
    struct AudioExporter
    {
        static bool renderToWav (const Pattern& pattern, double bpm, const KitSampler& liveKit,
                                 const juce::File& target, int repeats = 1);
        static juce::File tempFileFor (const juce::String& name, double bpm);
    };
}
