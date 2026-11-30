#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include "engine/GroovePlayer.h"
#include "engine/KitSampler.h"
#include "engine/PolySynth.h"
#include "library/LibraryManager.h"
#include "library/DrumMapLibrary.h"
#include "engine/ClipConverter.h"
#include "library/GrooveSearch.h"
#include "engine/UserKit.h"

#ifndef GV_MELODIC
 #define GV_MELODIC 0
#endif

// Snapshot of what the host told us in the most recent audio block.
// Written on the audio thread, read by the UI on a timer (lock-free atomics).
struct HostState
{
    std::atomic<bool>   hasHost        { false };  // false in Standalone / no playhead
    std::atomic<bool>   isPlaying      { false };
    std::atomic<bool>   isRecording    { false };
    std::atomic<double> bpm            { 120.0 };
    std::atomic<int>    timeSigNum     { 4 };
    std::atomic<int>    timeSigDen     { 4 };
    std::atomic<double> ppqPosition    { 0.0 };
    std::atomic<double> ppqLastBarStart{ 0.0 };
    std::atomic<double> sampleRate     { 44100.0 };
};

enum class OutputMode { BuiltIn = 0, MidiOut = 1, Both = 2 };

class GrooveVaultProcessor final : public juce::AudioProcessor,
                                   private juce::Timer
{
public:
    GrooveVaultProcessor();
    ~GrooveVaultProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- used by the editor (message thread) ----
    const HostState& getHostState() const noexcept { return hostState; }
    gv::GroovePlayer& getPlayer() noexcept          { return player; }
    gv::LibraryManager& getLibrary() noexcept       { return library; }

    void selectItem (juce::int64 itemId);
    juce::int64 getSelectedItemId() const noexcept  { return selectedItemId; }
    const gv::LibraryItem* getSelectedItem() const  { return library.findItem (selectedItemId); }

    // Half-time / double-time for the selected library groove: playback, drag, export.
    void setFeel (gv::Feel f);
    gv::Feel getFeel() const noexcept { return feel; }
    std::unique_ptr<gv::Pattern> loadPatternWithFeel (const gv::LibraryItem& item) const;

    // ---- your own samples on the built-in kit (Drums plugin) ----
   #if ! GV_MELODIC
    gv::UserKit& getUserKit() noexcept              { return userKit; }
    gv::KitSampler& getKit() noexcept               { return kit; }
   #endif

    // The loop that's loaded right now (for the pattern preview). Message thread.
    std::shared_ptr<const gv::Pattern> getLoadedPattern() const { return loadedPattern; }

    // ---- pattern search (Drums plugin) ----
    gv::GrooveSearch& getGrooveSearch() noexcept   { return grooveSearch; }
    void startSearchIndexing();                    // reads the library's grooves in the background
    gv::GrooveQuery searchQuery;
    bool searchHalfDouble = true;

    // Capture: notes played into the plugin's track while the DAW plays fill the search grid.
    struct CapturedNote { double ppq; int note; int velocity; };
    void setCaptureArmed (bool on)                { captureArmed.store (on); }
    bool isCaptureArmed() const noexcept          { return captureArmed.load(); }
    void drainCapturedNotes (std::vector<CapturedNote>& out);

    // Tempo used for export/drag: host tempo if there is a host, else the manual BPM.
    double getExportBpm() const;

    // ---- drum maps (Drums plugin) ----
    // The output map turns GrooveVault's GM-based notes into another drum VST's notes for
    // MIDI Out, drag and export. The built-in kit always plays the GM notes.
    gv::DrumMapLibrary& getDrumMaps() noexcept      { return drumMaps; }
    void setOutputMap (const juce::String& name);
    const juce::String& getOutputMapName() const noexcept { return outputMapName; }
    const gv::DrumMap& getOutputMap() const;
    std::array<int, 128> getOutputTable() const     { return getOutputMap().buildOutputTable(); }

    // ---- clip converter ----
    gv::ClipConverter& getConverter() noexcept      { return converter; }
    juce::String converterSourceMap { "General MIDI" };
    void previewConvertedClip();            // loads the converted clip into the player
    bool isPreviewingConverted() const noexcept { return previewingConverted; }
    void auditionInternalNote (int note)    { auditionNote.store (note); }

    // ---- starting/stopping the DAW from the plugin ----
    // Hosts that allow it (AudioPlayHead::canControlTransport) are driven directly. Ableton doesn't,
    // so the plugin can also send MIDI CCs to a virtual port (loopMIDI) that Ableton MIDI-maps to Play/Stop.
    static constexpr int dawPlayCC = 118, dawStopCC = 119, dawControlChannel = 16;
    juce::StringArray getMidiOutputNames() const;
    bool setTransportPort (const juce::String& deviceName);   // "" turns it off; false if it can't be opened
    const juce::String& getTransportPortName() const noexcept { return transportPortName; }
    bool canControlDaw() const noexcept { return transportOut != nullptr || hostCanControlTransport.load(); }
    void requestDawPlay (bool play);

    std::atomic<int> outputMode { (int) OutputMode::BuiltIn };

    // UI-only state (tab, filters, search) persisted with the project.
    juce::ValueTree uiState { "UI" };

    // Bumps whenever the library finishes loading, so editors know to refresh.
    std::atomic<int> libraryGeneration { 0 };
    std::atomic<int> searchGeneration { 0 };   // bumps when the search index finishes

private:
    void timerCallback() override;
    void updateHostState (gv::TransportInfo& t);

    HostState hostState;
    gv::GroovePlayer player;
    gv::LibraryManager library;
   #if GV_MELODIC
    gv::PolySynth synth;
   #else
    gv::KitSampler kit;
    gv::UserKit userKit { kit };
    juce::var pendingKit;
   #endif
    std::shared_ptr<const gv::Pattern> loadedPattern;

    juce::MidiBuffer generated, soundMidi, remapped;
    gv::DrumMapLibrary drumMaps;
    juce::String outputMapName { "General MIDI" };
    std::array<std::atomic<int>, 128> outputTable;
    std::atomic<int> outputTableGeneration { 0 };
    int seenTableGeneration = 0;              // audio thread
    std::atomic<int> auditionNote { -1 };
    gv::ClipConverter converter;
    bool previewingConverted = false;
    juce::String pendingConverterPath, pendingConverterAssign, pendingOutputMap;
    juce::int64 selectedItemId = 0;
    juce::int64 pendingRestoreId = 0;
    gv::Feel feel = gv::Feel::Normal;
    gv::GrooveSearch grooveSearch;

    std::atomic<bool> captureArmed { false };
    std::array<CapturedNote, 512> captureBuffer {};
    juce::AbstractFifo captureFifo { 512 };

    std::unique_ptr<juce::MidiOutput> transportOut;
    juce::String transportPortName, pendingTransportPort;
    std::atomic<bool> hostCanControlTransport { false };
    std::atomic<int>  hostTransportRequest { 0 };   // 1 = play, 2 = stop (handled on the audio thread)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrooveVaultProcessor)
};
