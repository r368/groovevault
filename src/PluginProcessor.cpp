#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "export/MidiExporter.h"

GrooveVaultProcessor::GrooveVaultProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    gv::MidiExporter::cleanOldTempFiles();
    for (int n = 0; n < 128; ++n) outputTable[(size_t) n].store (n);
    setOutputMap (outputMapName);
    library.start();
    startTimerHz (20);
}

GrooveVaultProcessor::~GrooveVaultProcessor()
{
    stopTimer();
    transportOut.reset();
}

void GrooveVaultProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostState.sampleRate.store (sampleRate);
    player.prepare (sampleRate);
   #if GV_MELODIC
    synth.prepare (sampleRate, samplesPerBlock);
   #else
    kit.prepare (sampleRate);
   #endif
    generated.ensureSize (4096);
    remapped.ensureSize (4096);
    soundMidi.ensureSize (8192);
    juce::ignoreUnused (samplesPerBlock);
}

bool GrooveVaultProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void GrooveVaultProcessor::updateHostState (gv::TransportInfo& t)
{
    t = {};
    auto* ph = getPlayHead();
    const auto pos = ph != nullptr ? ph->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();

    if (! pos.hasValue())
    {
        hostState.hasHost.store (false);
        hostState.isPlaying.store (false);
        t.bpm = hostState.bpm.load();
        return;
    }

    hostCanControlTransport.store (ph->canControlTransport());
    if (const int req = hostTransportRequest.exchange (0); req != 0 && ph->canControlTransport())
        ph->transportPlay (req == 1);

    t.hasHost      = true;
    t.hostPlaying  = pos->getIsPlaying();
    t.bpm          = pos->getBpm().orFallback (hostState.bpm.load());
    t.ppq          = pos->getPpqPosition().orFallback (0.0);
    t.lastBarStart = pos->getPpqPositionOfLastBarStart().orFallback (0.0);
    if (auto sig = pos->getTimeSignature())
    {
        t.timeSigNum = sig->numerator;
        t.timeSigDen = sig->denominator;
    }

    hostState.hasHost.store (true);
    hostState.isPlaying.store (t.hostPlaying);
    hostState.isRecording.store (pos->getIsRecording());
    hostState.bpm.store (t.bpm);
    hostState.timeSigNum.store (t.timeSigNum);
    hostState.timeSigDen.store (t.timeSigDen);
    hostState.ppqPosition.store (t.ppq);
    hostState.ppqLastBarStart.store (t.lastBarStart);
}

void GrooveVaultProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    gv::TransportInfo t;
    updateHostState (t);

    buffer.clear();

    generated.clear();
    player.process (t, n, generated);

    // One-shot note from the converter's audition buttons.
    const int aud = auditionNote.exchange (-1);
    if (juce::isPositiveAndBelow (aud, 128))
    {
        generated.addEvent (juce::MidiMessage::noteOn (10, aud, (juce::uint8) 110), 0);
        generated.addEvent (juce::MidiMessage::noteOff (10, aud), juce::jmax (0, n - 1));
    }

    const auto mode = (OutputMode) outputMode.load();

    // Built-in sound plays the groove plus whatever MIDI comes in (so you can play it too).
    if (mode != OutputMode::MidiOut)
    {
        soundMidi.clear();
        soundMidi.addEvents (midi, 0, n, 0);
        soundMidi.addEvents (generated, 0, n, 0);
       #if GV_MELODIC
        synth.render (buffer, soundMidi);
       #else
        kit.render (buffer, soundMidi);
       #endif
    }

    // Incoming MIDI always passes through; the groove is added in MIDI Out / Both,
    // translated through the output drum map.
    if (mode != OutputMode::BuiltIn)
    {
       #if GV_MELODIC
        midi.addEvents (generated, 0, n, 0);
       #else
        const int gen = outputTableGeneration.load();
        if (gen != seenTableGeneration)
        {
            seenTableGeneration = gen;
            midi.addEvent (juce::MidiMessage::allNotesOff (10), 0);   // map changed: don't leave notes hanging
        }

        remapped.clear();
        for (const auto meta : generated)
        {
            auto m = meta.getMessage();
            if (m.isNoteOnOrOff())
            {
                const int to = outputTable[(size_t) m.getNoteNumber()].load (std::memory_order_relaxed);
                if (! juce::isPositiveAndBelow (to, 128))
                    continue;
                m.setNoteNumber (to);
            }
            remapped.addEvent (m, meta.samplePosition);
        }
        midi.addEvents (remapped, 0, n, 0);
       #endif
    }
}

// ------------------------------------------------------------- message thread
void GrooveVaultProcessor::timerCallback()
{
    player.collectGarbage();

    if (pendingTransportPort.isNotEmpty())
    {
        setTransportPort (pendingTransportPort);   // MIDI devices are opened on the message thread
        pendingTransportPort.clear();
    }

    if (pendingOutputMap.isNotEmpty())
    {
        setOutputMap (pendingOutputMap);
        pendingOutputMap.clear();
    }

    if (pendingConverterPath.isNotEmpty())
    {
        juce::String err;
        if (converter.load (juce::File (pendingConverterPath), err))
        {
            if (const auto* src = drumMaps.find (converterSourceMap)) converter.autoAssign (*src);
            converter.assignmentsFromString (pendingConverterAssign);
        }
        pendingConverterPath.clear();
        pendingConverterAssign.clear();
        ++libraryGeneration;
    }

    if (library.collectIfReady())
        ++libraryGeneration;

    if (pendingRestoreId != 0 && library.getState() == gv::LibraryManager::State::Ready)
    {
        selectItem (pendingRestoreId);
        pendingRestoreId = 0;
        ++libraryGeneration;   // lets an open editor show the restored selection
    }
}

void GrooveVaultProcessor::selectItem (juce::int64 itemId)
{
    if (auto* item = library.findItem (itemId))
    {
        if (auto pattern = gv::LibraryManager::loadPattern (*item))
        {
            selectedItemId = itemId;
            previewingConverted = false;
            player.setPattern (std::move (pattern));
        }
    }
}

void GrooveVaultProcessor::setOutputMap (const juce::String& name)
{
    const auto* map = drumMaps.find (name);
    if (map == nullptr)
        map = &drumMaps.getMaps().front();
    outputMapName = map->name;

    const auto table = map->buildOutputTable();
    for (int n = 0; n < 128; ++n)
        outputTable[(size_t) n].store (table[(size_t) n]);
    ++outputTableGeneration;
}

const gv::DrumMap& GrooveVaultProcessor::getOutputMap() const
{
    if (auto* m = drumMaps.find (outputMapName))
        return *m;
    return drumMaps.getMaps().front();
}

void GrooveVaultProcessor::previewConvertedClip()
{
    if (auto p = converter.buildPattern())
    {
        player.setPattern (std::move (p));
        selectedItemId = 0;
        previewingConverted = true;
    }
}

juce::StringArray GrooveVaultProcessor::getMidiOutputNames() const
{
    juce::StringArray names;
    for (auto& d : juce::MidiOutput::getAvailableDevices())
        names.add (d.name);
    return names;
}

bool GrooveVaultProcessor::setTransportPort (const juce::String& deviceName)
{
    transportOut.reset();
    transportPortName.clear();
    if (deviceName.isEmpty())
        return true;

    for (auto& d : juce::MidiOutput::getAvailableDevices())
    {
        if (d.name == deviceName)
        {
            transportOut = juce::MidiOutput::openDevice (d.identifier);
            if (transportOut != nullptr)
            {
                transportPortName = deviceName;
                return true;
            }
        }
    }
    return false;
}

void GrooveVaultProcessor::requestDawPlay (bool play)
{
    if (transportOut != nullptr)
    {
        // Press-and-release, so Ableton's MIDI-mapped Play/Stop buttons see one clean press.
        const int cc = play ? dawPlayCC : dawStopCC;
        transportOut->sendMessageNow (juce::MidiMessage::controllerEvent (dawControlChannel, cc, 127));
        transportOut->sendMessageNow (juce::MidiMessage::controllerEvent (dawControlChannel, cc, 0));
        return;
    }
    hostTransportRequest.store (play ? 1 : 2);
}

double GrooveVaultProcessor::getExportBpm() const
{
    return hostState.hasHost.load() ? hostState.bpm.load() : player.manualBpm.load();
}

void GrooveVaultProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("GrooveVaultState");
    state.setProperty ("version", JucePlugin_VersionString, nullptr);
    state.setProperty ("selectedItem", (juce::int64) selectedItemId, nullptr);
    state.setProperty ("outputMode", outputMode.load(), nullptr);
    state.setProperty ("followHost", player.followHost.load(), nullptr);
    state.setProperty ("switchInstantly", player.switchInstantly.load(), nullptr);
    state.setProperty ("useHostTempo", player.useHostTempo.load(), nullptr);
    state.setProperty ("manualBpm", player.manualBpm.load(), nullptr);
    state.setProperty ("outputMap", outputMapName, nullptr);
    state.setProperty ("transportPort", transportPortName, nullptr);
    state.setProperty ("convSourceMap", converterSourceMap, nullptr);
    if (converter.isLoaded() && converter.getSourceFile().existsAsFile())
    {
        state.setProperty ("convClip", converter.getSourceFile().getFullPathName(), nullptr);
        state.setProperty ("convAssign", converter.assignmentsToString(), nullptr);
    }
    state.appendChild (uiState.createCopy(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GrooveVaultProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType ("GrooveVaultState"))
        return;

    outputMode.store (juce::jlimit (0, 2, (int) state.getProperty ("outputMode", 0)));
    player.followHost.store ((bool) state.getProperty ("followHost", true));
    player.switchInstantly.store ((bool) state.getProperty ("switchInstantly", false));
    player.useHostTempo.store ((bool) state.getProperty ("useHostTempo", true));
    player.manualBpm.store ((double) state.getProperty ("manualBpm", 120.0));

    auto ui = state.getChildWithName ("UI");
    if (ui.isValid())
        uiState.copyPropertiesAndChildrenFrom (ui, nullptr);

    pendingOutputMap       = state.getProperty ("outputMap", "General MIDI").toString();
    pendingTransportPort   = state.getProperty ("transportPort").toString();
    converterSourceMap     = state.getProperty ("convSourceMap", "General MIDI").toString();
    pendingConverterPath   = state.getProperty ("convClip").toString();
    pendingConverterAssign = state.getProperty ("convAssign").toString();

    // Some hosts call this off the message thread, so the selection is restored by the timer.
    pendingRestoreId = (juce::int64) state.getProperty ("selectedItem", 0);
}

juce::AudioProcessorEditor* GrooveVaultProcessor::createEditor()
{
    return new GrooveVaultEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GrooveVaultProcessor();
}
