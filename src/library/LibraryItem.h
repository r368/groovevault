#pragma once

#include <juce_core/juce_core.h>

namespace gv
{
    struct LibraryItem
    {
        juce::int64  id = 0;
        juce::String name;
        juce::String source;        // "Groove MIDI Dataset", "GrooveVault Melodic Pack", "User", "Converted"
        juce::String licence;       // e.g. "CC BY 4.0"
        juce::String path;          // absolute path to the .mid file
        double       bpm = 120.0;   // tempo the groove was played at
        int          timeSigNum = 4, timeSigDen = 4;
        double       bars = 4.0;
        double       startBeat = 0.0;    // slice start inside the file, quarter notes
        double       lengthBeats = 16.0; // loop length, quarter notes
        juce::String style;         // primary style, lower case ("funk", "hiphop")
        juce::String tags;          // space separated extra tags
        juce::String kind;          // "beat", "fill", "chords", "bass", "melodic"
        bool         favourite = false;
        int          playCount = 0;
        juce::int64  lastPlayed = 0; // ms since epoch

        juce::String timeSigText() const { return juce::String (timeSigNum) + "/" + juce::String (timeSigDen); }
        double quartersPerBar() const    { return 4.0 * timeSigNum / juce::jmax (1, timeSigDen); }
    };
}
