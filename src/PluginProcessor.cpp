#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "export/MidiExporter.h"
#include <set>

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
    userKit.rebuild();   // your samples at the new rate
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

    // Search capture: remember the notes the track plays into us, with their song position.
    if (captureArmed.load (std::memory_order_relaxed) && t.hasHost && t.hostPlaying)
    {
        const double sr = juce::jmax (1.0, hostState.sampleRate.load());
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (! m.isNoteOn())
                continue;
            const auto w = captureFifo.write (1);
            if (w.blockSize1 > 0)
                captureBuffer[(size_t) w.startIndex1] = { t.ppq + meta.samplePosition / sr * t.bpm / 60.0,
                                                          m.getNoteNumber(), m.getVelocity() };
        }
    }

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
   #if ! GV_MELODIC
    userKit.collectGarbage();
    if (! pendingKit.isVoid())
    {
        juce::StringArray missing;
        userKit.fromJson (pendingKit, missing);
        pendingKit = juce::var();
    }
   #endif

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

    if (grooveSearch.collectIfReady())
        ++searchGeneration;

    if (pendingRestoreId != 0 && library.getState() == gv::LibraryManager::State::Ready)
    {
        selectItem (pendingRestoreId);
        pendingRestoreId = 0;
        ++libraryGeneration;   // lets an open editor show the restored selection
    }
}

void GrooveVaultProcessor::drainCapturedNotes (std::vector<CapturedNote>& out)
{
    const auto r = captureFifo.read (captureFifo.getNumReady());
    for (int i = 0; i < r.blockSize1; ++i) out.push_back (captureBuffer[(size_t) (r.startIndex1 + i)]);
    for (int i = 0; i < r.blockSize2; ++i) out.push_back (captureBuffer[(size_t) (r.startIndex2 + i)]);
}

std::unique_ptr<gv::Pattern> GrooveVaultProcessor::loadPatternWithFeel (const gv::LibraryItem& item) const
{
    auto p = gv::LibraryManager::loadPattern (item);
    if (p != nullptr)
        gv::applyFeel (*p, feel);
    return p;
}

void GrooveVaultProcessor::setFeel (gv::Feel f)
{
    if (f == feel)
        return;
    feel = f;
    if (selectedItemId != 0 && ! previewingConverted)
        selectItem (selectedItemId);
}

void GrooveVaultProcessor::startSearchIndexing()
{
    if (grooveSearch.isIndexing() || grooveSearch.hasIndex()
        || library.getState() != gv::LibraryManager::State::Ready)
        return;

    std::vector<juce::String> paths;
    std::set<juce::String> seen;
    for (auto& it : library.getItems())
        if (it.bars <= 8.0 && seen.insert (it.path).second)
            paths.push_back (it.path);
    grooveSearch.startIndexing (std::move (paths));
}

void GrooveVaultProcessor::selectItem (juce::int64 itemId)
{
    if (auto* item = library.findItem (itemId))
    {
        if (auto pattern = loadPatternWithFeel (*item))
        {
            loadedPattern = std::make_shared<const gv::Pattern> (*pattern);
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
        loadedPattern = std::make_shared<const gv::Pattern> (*p);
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
    state.setProperty ("feel", (int) feel, nullptr);
   #if ! GV_MELODIC
    if (userKit.numLoaded() > 0 || userKit.name != "Built-in kit")
        state.setProperty ("kit", juce::JSON::toString (userKit.toJson(), true), nullptr);
   #endif
    state.setProperty ("searchQuery", searchQuery.toString(), nullptr);
    state.setProperty ("searchHalfDouble", searchHalfDouble, nullptr);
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
    feel                   = (gv::Feel) juce::jlimit (0, 2, (int) state.getProperty ("feel", 0));
   #if ! GV_MELODIC
    if (state.hasProperty ("kit"))
        pendingKit = juce::JSON::parse (state.getProperty ("kit").toString());   // loaded on the message thread
   #endif
    searchQuery            = gv::GrooveQuery::fromString (state.getProperty ("searchQuery").toString());
    searchHalfDouble       = (bool) state.getProperty ("searchHalfDouble", true);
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
