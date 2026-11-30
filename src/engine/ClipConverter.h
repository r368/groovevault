#pragma once

#include "DrumMap.h"
#include "Pattern.h"
#include <map>
#include <memory>

namespace gv
{
    // One MIDI clip being converted: which source note is which drum.
    // Message thread only.
    class ClipConverter
    {
    public:
        struct NoteStat { int note = 0, hits = 0, minVel = 127, maxVel = 0; };

        bool load (const juce::File& file, juce::String& error);
        bool loadFromMidi (const juce::MidiFile& mf, const juce::String& name, juce::String& error);
        bool isLoaded() const noexcept { return loaded; }
        void clear();

        // Assigns every note using `source` (the map the clip was made for); falls back to GM,
        // then leaves the note unassigned.
        void autoAssign (const DrumMap& source);

        static constexpr int ignore = -1;
        void setAssignment (int note, int lane) { assignment[note] = lane; }
        int  getAssignment (int note) const;

        const std::vector<NoteStat>& getNotes() const noexcept { return notes; }
        const juce::String& getName() const noexcept { return name; }
        const juce::File& getSourceFile() const noexcept { return sourceFile; }
        double getBpm() const noexcept          { return bpm; }
        double getLengthBeats() const noexcept  { return lengthBeats; }
        int    getBars() const noexcept;
        int    getTimeSigNum() const noexcept   { return tsNum; }
        int    getTimeSigDen() const noexcept   { return tsDen; }
        int    numUnassigned() const;

        // Loop in GrooveVault's internal drum notes (GM-based), ready for the player, kit and exporter.
        std::unique_ptr<Pattern> buildPattern() const;

        // Persistence (assignments as "note:lane,note:lane").
        juce::String assignmentsToString() const;
        void assignmentsFromString (const juce::String& s);

    private:
        juce::MidiFile midi;
        juce::File sourceFile;
        juce::String name;
        std::vector<NoteStat> notes;
        std::map<int, int> assignment;
        double bpm = 120.0, lengthBeats = 16.0;
        int tsNum = 4, tsDen = 4;
        bool loaded = false;
    };
}
