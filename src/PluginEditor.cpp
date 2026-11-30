#include "PluginEditor.h"
#include "export/MidiExporter.h"
#include "library/Recommender.h"
#include <cmath>
#include <set>

namespace theme = gv::theme;

namespace
{
    constexpr const char* allLabel = "All";
    const char* flavourName()  { return GV_MELODIC ? "Melodic" : "Drums"; }
    const char* builtInLabel() { return GV_MELODIC ? "Built-in synth" : "Built-in kit"; }

    juce::String prettyStyle (const juce::String& s) { return s.substring (0, 1).toUpperCase() + s.substring (1); }
}

// ------------------------------------------------------------------- Editor
GrooveVaultEditor::GrooveVaultEditor (GrooveVaultProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    // Header
    addAndMakeVisible (auditionButton);
    auditionButton.onClick = [this]
    {
        if (processor.canControlDaw())
        {
            // Start/stop the DAW itself; the groove follows its timeline.
            processor.requestDawPlay (! processor.getHostState().isPlaying.load());
            return;
        }
        auto& pl = processor.getPlayer();
        pl.auditioning.store (! pl.auditioning.load());
        updateTransportButtons();
    };
    addAndMakeVisible (aboutButton);
    aboutButton.onClick = [this] { showAbout(); };

    addAndMakeVisible (followHostToggle);
    followHostToggle.setToggleState (processor.getPlayer().followHost.load(), juce::dontSendNotification);
    followHostToggle.setTooltip ("When the DAW plays, the selected groove plays along in time.");
    followHostToggle.onClick = [this] { processor.getPlayer().followHost.store (followHostToggle.getToggleState()); };

    addAndMakeVisible (switchInstantToggle);
    switchInstantToggle.setToggleState (processor.getPlayer().switchInstantly.load(), juce::dontSendNotification);
    switchInstantToggle.setTooltip ("Off: a new selection starts on the next bar. On: it switches straight away.");
    switchInstantToggle.onClick = [this] { processor.getPlayer().switchInstantly.store (switchInstantToggle.getToggleState()); };

    // Tabs
    for (auto* b : { &tabForBpm, &tabLibrary, &tabFavourites, &tabSearch, &tabConvert, &tabMostPlayed, &tabHistory, &tabConverted })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonColourId, theme::panel);
    }
    tabForBpm.setToggleState (true, juce::dontSendNotification);
    tabForBpm.onClick     = [this] { setTab (Tab::ForThisBpm); };
    tabLibrary.onClick    = [this] { setTab (Tab::Library); };
    tabFavourites.onClick = [this] { setTab (Tab::Favourites); };
    tabConvert.onClick    = [this] { setTab (Tab::Convert); };
    tabConvert.setTooltip ("Remap a MIDI clip from one drum VST's notes to another's");
    tabConvert.setVisible (! GV_MELODIC);
    tabSearch.onClick     = [this] { setTab (Tab::Search); };
    tabSearch.setTooltip ("Put kicks and snares on a grid (or capture a clip) and find grooves that match");
    tabSearch.setVisible (! GV_MELODIC);
    for (auto* b : { &tabMostPlayed, &tabHistory })   { b->setEnabled (false); b->setTooltip ("Coming in Phase 2"); }
    tabConverted.setEnabled (false);
    tabConverted.setTooltip ("Coming in Phase 3 (sample to MIDI)");

    // Filters
    addAndMakeVisible (search);
    search.setTextToShowWhenEmpty ("Search name or tags...", theme::dimText);
    search.onTextChange = [this] { rebuildView(); saveUiState(); };

    for (auto* c : { &styleBox, &sigBox, &kindBox, &barsBox, &sourceBox })
    {
        addAndMakeVisible (c);
        c->onChange = [this] { if (! restoring) { rebuildView(); saveUiState(); } };
    }
    styleBox.setTooltip ("Style");  sigBox.setTooltip (GV_MELODIC ? "Key" : "Time signature");
    kindBox.setTooltip ("Type");    barsBox.setTooltip ("Length in bars");  sourceBox.setTooltip ("Source pack");

    // List
    addChildComponent (list);   // shown once the library is ready
    list.onSelect          = [this] (const gv::LibraryItem& it) { selectFromUi (it); };
    list.onPlay            = [this] (const gv::LibraryItem& it) { playFromUi (it); };
    list.onToggleFavourite = [this] (const gv::LibraryItem& it) { toggleFavourite (it); };
    list.onDragOut         = [this] (const gv::LibraryItem& it, juce::Component* src) { dragOut (it, src); };

    // Footer: output mode
    outBuiltIn.setButtonText (builtInLabel());
    for (auto* b : { &outBuiltIn, &outMidi, &outBoth })
    {
        addAndMakeVisible (b);
        b->setRadioGroupId (1001);
    }
    const auto mode = processor.outputMode.load();
    outBuiltIn.setToggleState (mode == 0, juce::dontSendNotification);
    outMidi.setToggleState (mode == 1, juce::dontSendNotification);
    outBoth.setToggleState (mode == 2, juce::dontSendNotification);
    outBuiltIn.onClick = [this] { if (outBuiltIn.getToggleState()) processor.outputMode.store (0); };
    outMidi.onClick    = [this] { if (outMidi.getToggleState())    processor.outputMode.store (1); };
    outBoth.onClick    = [this] { if (outBoth.getToggleState())    processor.outputMode.store (2); };
    outMidi.setTooltip ("Send the groove as MIDI to another track (see README for Ableton routing).");

    // Footer: DAW transport control
    addAndMakeVisible (dawLinkLabel);
    dawLinkLabel.setColour (juce::Label::textColourId, theme::dimText);
    dawLinkLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (dawLinkBox);
    dawLinkBox.setTooltip ("Ableton: pick your loopMIDI port, then MIDI-map Ableton's Play/Stop to GrooveVault's Play DAW button (see README).");
    rebuildDawLinkChoices();
    dawLinkBox.onChange = [this]
    {
        const auto name = dawLinkBox.getSelectedId() > 1 ? dawLinkBox.getText() : juce::String();
        if (! processor.setTransportPort (name))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open MIDI port",
                "GrooveVault couldn't open \"" + name + "\". If Ableton has it open as an output too, untick its Track/Remote output.", "OK", this);
            dawLinkBox.setSelectedId (1, juce::dontSendNotification);
        }
        updateTransportButtons();
    };

    // Footer: tempo for the audition clock
    addAndMakeVisible (useHostTempoToggle);
    useHostTempoToggle.setToggleState (processor.getPlayer().useHostTempo.load(), juce::dontSendNotification);
    useHostTempoToggle.setTooltip ("When the DAW is stopped, audition at the DAW's tempo. Untick to use the BPM slider.");
    useHostTempoToggle.onClick = [this] { processor.getPlayer().useHostTempo.store (useHostTempoToggle.getToggleState()); };

    addAndMakeVisible (manualBpm);
    manualBpm.setSliderStyle (juce::Slider::LinearHorizontal);
    manualBpm.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
    manualBpm.setRange (40.0, 240.0, 1.0);
    manualBpm.setValue (processor.getPlayer().manualBpm.load(), juce::dontSendNotification);
    manualBpm.setTextValueSuffix (" bpm");
    manualBpm.onValueChange = [this] { processor.getPlayer().manualBpm.store (manualBpm.getValue()); rebuildView(); };

    addAndMakeVisible (feelBox);
    feelBox.addItem ("Feel: Normal", 1);
    feelBox.addItem ("Feel: Half-time", 2);
    feelBox.addItem ("Feel: Double-time", 3);
    feelBox.setTooltip ("Half-time stretches the groove to twice as long, double-time squeezes it to half. "
                        "Applies to playback, drag and export.");
    feelBox.onChange = [this]
    {
        processor.setFeel ((gv::Feel) (feelBox.getSelectedId() - 1));
        repaint (infoArea);
    };
    showFeel();

    addAndMakeVisible (exportButton);
    exportButton.setTooltip ("Save the selected groove as a .mid file at the current tempo.");
    exportButton.onClick = [this] { exportSelected(); };

    dragButton = std::make_unique<gv::DragButton>();
    addAndMakeVisible (*dragButton);
    dragButton->onDrag = [this] (juce::Component* src)
    {
        if (auto* item = processor.getSelectedItem())
            dragOut (*item, src);
    };

   #if ! GV_MELODIC
    addAndMakeVisible (mapLabel);
    mapLabel.setColour (juce::Label::textColourId, theme::dimText);
    addAndMakeVisible (mapBox);
    mapBox.setTooltip ("The drum VST your MIDI goes to. Applies to MIDI Out, drag and export.");
    mapBox.onChange = [this]
    {
        if (mapBox.getSelectedId() <= 0) return;
        processor.setOutputMap (mapBox.getText());
        if (convertPanel != nullptr) convertPanel->refresh();
    };
    addAndMakeVisible (mapsButton);
    mapsButton.onClick = [this] { showMapsMenu(); };
    rebuildMapChoices();

    convertPanel = std::make_unique<gv::ConvertPanel> (processor);
    addChildComponent (*convertPanel);
    convertPanel->onDragOut = [this] (juce::Component* src) { dragConverted (src); };
    convertPanel->onExport  = [this] { exportConverted(); };
    convertPanel->onSavedToLibrary = [this] (juce::int64) { rebuildFilterChoices(); rebuildView(); };

    searchPanel = std::make_unique<gv::SearchPanel> (processor);
    addChildComponent (*searchPanel);
    searchPanel->onQueryChanged = [this] { rebuildView(); };
   #endif

    setResizable (true, true);
    setResizeLimits (900, 640, 2400, 1600);
    setSize ((int) processor.uiState.getProperty ("w", 1040), (int) processor.uiState.getProperty ("h", 720));

    updateTransportButtons();
    timerCallback();
    startTimerHz (30);
}

GrooveVaultEditor::~GrooveVaultEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// ------------------------------------------------------------- library/view
void GrooveVaultEditor::libraryLoaded()
{
    restoring = true;
    rebuildFilterChoices();
    restoreUiState();
    restoring = false;
    list.setVisible (true);
    rebuildView();
    list.setSelectedId (processor.getSelectedItemId(), true);
    dragButton->setEnabledState (processor.getSelectedItem() != nullptr);
    if (convertPanel != nullptr) { rebuildMapChoices(); convertPanel->refresh(); }
    if (searchPanel != nullptr) searchPanel->refreshMaps();
    layoutMain();
    repaint();
}

void GrooveVaultEditor::rebuildFilterChoices()
{
    std::set<juce::String> styles, sigs, kinds, srcs;
    for (auto& it : processor.getLibrary().getItems())
    {
        styles.insert (it.style);
       #if GV_MELODIC
        sigs.insert (it.tags.upToFirstOccurrenceOf (" ", false, false));   // key, e.g. "Am"
       #else
        sigs.insert (it.timeSigText());
       #endif
        kinds.insert (it.kind);
        srcs.insert (it.source);
    }

    auto fill = [] (juce::ComboBox& box, const juce::String& title, const std::set<juce::String>& values, bool pretty)
    {
        box.clear (juce::dontSendNotification);
        box.addItem (title + ": " + allLabel, 1);
        int id = 2;
        for (auto& v : values)
            box.addItem (pretty ? prettyStyle (v) : v, id++);
        box.setSelectedId (1, juce::dontSendNotification);
    };

    fill (styleBox, "Style", styles, true);
    fill (sigBox, GV_MELODIC ? "Key" : "Sig", sigs, false);
    fill (kindBox, "Type", kinds, true);
    fill (sourceBox, "Source", srcs, false);

    barsBox.clear (juce::dontSendNotification);
    barsBox.addItem (juce::String ("Bars: ") + allLabel, 1);
    barsBox.addItem ("1 bar", 2);
    barsBox.addItem ("2 bars", 3);
    barsBox.addItem ("4 bars", 4);
    barsBox.addItem ("8 bars", 5);
    barsBox.addItem ("Longer", 6);
    barsBox.setSelectedId (1, juce::dontSendNotification);
}

double GrooveVaultEditor::rankingBpm() const
{
    const auto& hs = processor.getHostState();
    return hs.hasHost.load() ? hs.bpm.load() : processor.getPlayer().manualBpm.load();
}

void GrooveVaultEditor::rebuildView()
{
    auto& lib = processor.getLibrary();
    if (lib.getState() != gv::LibraryManager::State::Ready)
        return;

    auto selectedText = [] (juce::ComboBox& b) { return b.getSelectedId() > 1 ? b.getText() : juce::String(); };
    const auto style = selectedText (styleBox).toLowerCase();
    const auto sig   = selectedText (sigBox);
    const auto kind  = selectedText (kindBox).toLowerCase();
    const auto src   = selectedText (sourceBox);
    const int  barsId = barsBox.getSelectedId();

    juce::StringArray tokens;
    tokens.addTokens (search.getText().toLowerCase(), " ", "\"");
    tokens.removeEmptyStrings();

    std::vector<const gv::LibraryItem*> view;
    for (auto& it : lib.getItems())
    {
        if (currentTab == Tab::Favourites && ! it.favourite) continue;
        if (style.isNotEmpty() && it.style != style)         continue;
       #if GV_MELODIC
        if (sig.isNotEmpty()   && it.tags.upToFirstOccurrenceOf (" ", false, false) != sig) continue;
       #else
        if (sig.isNotEmpty()   && it.timeSigText() != sig)   continue;
       #endif
        if (kind.isNotEmpty()  && it.kind != kind)           continue;
        if (src.isNotEmpty()   && it.source != src)          continue;
        if (barsId > 1)
        {
            const int b = juce::roundToInt (it.bars);
            const bool ok = barsId == 2 ? b == 1 : barsId == 3 ? b == 2 : barsId == 4 ? b == 4
                          : barsId == 5 ? b == 8 : b > 8;
            if (! ok) continue;
        }
        if (! tokens.isEmpty())
        {
            const auto hay = (it.name + " " + it.tags + " " + it.style + " " + it.kind).toLowerCase();
            bool all = true;
            for (auto& tkn : tokens)
                if (! hay.contains (tkn)) { all = false; break; }
            if (! all) continue;
        }
        view.push_back (&it);
    }

    if (currentTab == Tab::Search)
    {
        runSearch (view);
        return;
    }

    if (currentTab == Tab::ForThisBpm)
    {
        const auto* sel = processor.getSelectedItem();
        const auto preferred = style.isNotEmpty() ? style : (sel != nullptr ? sel->style : juce::String());
        const auto ranked = gv::Recommender::rank (view, rankingBpm(), preferred, 50);
        std::vector<const gv::LibraryItem*> top;
        top.reserve (ranked.size());
        for (int i : ranked) top.push_back (view[(size_t) i]);
        view = std::move (top);
    }

    lastRankBpm = rankingBpm();
    list.setItems (std::move (view));
    list.setSelectedId (processor.getSelectedItemId(), false);
}

void GrooveVaultEditor::runSearch (const std::vector<const gv::LibraryItem*>& filtered)
{
    auto& gs = processor.getGrooveSearch();
    if (! gs.hasIndex())
        processor.startSearchIndexing();

    searchShown.clear();
    searchFeel.clear();
    if (! gs.isIndexing())
    {
        const auto results = gs.search (processor.searchQuery, filtered, processor.searchHalfDouble, rankingBpm());
        searchShown.reserve (results.size());
        for (auto& r : results)
        {
            auto copy = *r.item;
            copy.name = juce::String (juce::roundToInt (r.score * 100.0f)) + "%  "
                      + (r.feel == gv::Feel::Normal ? juce::String() : "[" + gv::feelName (r.feel) + "]  ") + copy.name;
            searchShown.push_back (copy);
            searchFeel[copy.id] = r.feel;
        }
        if (searchPanel != nullptr)
            searchPanel->setResultCount (processor.searchQuery.isEmpty() ? -1 : (int) results.size());
    }

    std::vector<const gv::LibraryItem*> view;
    for (auto& it : searchShown) view.push_back (&it);
    lastRankBpm = rankingBpm();
    list.setItems (std::move (view));
    list.setSelectedId (processor.getSelectedItemId(), false);
}

void GrooveVaultEditor::showFeel()
{
    feelBox.setSelectedId ((int) processor.getFeel() + 1, juce::dontSendNotification);
}

void GrooveVaultEditor::setTab (Tab t)
{
    currentTab = t;
    tabForBpm.setToggleState (t == Tab::ForThisBpm, juce::dontSendNotification);
    tabLibrary.setToggleState (t == Tab::Library, juce::dontSendNotification);
    tabFavourites.setToggleState (t == Tab::Favourites, juce::dontSendNotification);
    tabConvert.setToggleState (t == Tab::Convert, juce::dontSendNotification);
    tabSearch.setToggleState (t == Tab::Search, juce::dontSendNotification);
    layoutMain();
    if (t != Tab::Convert) rebuildView();
    saveUiState();
    repaint();
}

void GrooveVaultEditor::saveUiState()
{
    if (restoring) return;
    auto& ui = processor.uiState;
    ui.setProperty ("tab", (int) currentTab, nullptr);
    ui.setProperty ("search", search.getText(), nullptr);
    ui.setProperty ("style", styleBox.getSelectedId() > 1 ? styleBox.getText() : juce::String(), nullptr);
    ui.setProperty ("sig", sigBox.getSelectedId() > 1 ? sigBox.getText() : juce::String(), nullptr);
    ui.setProperty ("kind", kindBox.getSelectedId() > 1 ? kindBox.getText() : juce::String(), nullptr);
    ui.setProperty ("bars", barsBox.getSelectedId(), nullptr);
    ui.setProperty ("source", sourceBox.getSelectedId() > 1 ? sourceBox.getText() : juce::String(), nullptr);
}

void GrooveVaultEditor::restoreUiState()
{
    auto& ui = processor.uiState;
    auto pick = [] (juce::ComboBox& box, const juce::String& text)
    {
        for (int i = 0; i < box.getNumItems(); ++i)
            if (text.isNotEmpty() && box.getItemText (i) == text)
                return box.setSelectedItemIndex (i, juce::dontSendNotification);
    };
    search.setText (ui.getProperty ("search").toString(), false);
    pick (styleBox, ui.getProperty ("style").toString());
    pick (sigBox, ui.getProperty ("sig").toString());
    pick (kindBox, ui.getProperty ("kind").toString());
    pick (sourceBox, ui.getProperty ("source").toString());
    barsBox.setSelectedId (juce::jlimit (1, 6, (int) ui.getProperty ("bars", 1)), juce::dontSendNotification);

    currentTab = (Tab) juce::jlimit (0, GV_MELODIC ? 2 : 4, (int) ui.getProperty ("tab", 0));
    tabSearch.setToggleState (currentTab == Tab::Search, juce::dontSendNotification);
    tabConvert.setToggleState (currentTab == Tab::Convert, juce::dontSendNotification);
    tabForBpm.setToggleState (currentTab == Tab::ForThisBpm, juce::dontSendNotification);
    tabLibrary.setToggleState (currentTab == Tab::Library, juce::dontSendNotification);
    tabFavourites.setToggleState (currentTab == Tab::Favourites, juce::dontSendNotification);
}

// ------------------------------------------------------------- interactions
void GrooveVaultEditor::selectFromUi (const gv::LibraryItem& item)
{
    // A pattern-search result plays at the feel it matched at (half-time, double-time).
    if (currentTab == Tab::Search)
        if (auto f = searchFeel.find (item.id); f != searchFeel.end() && f->second != processor.getFeel())
        {
            processor.setFeel (f->second);
            showFeel();
        }
    processor.selectItem (item.id);
    dragButton->setEnabledState (true);
    repaint (infoArea);
}

void GrooveVaultEditor::playFromUi (const gv::LibraryItem& item)
{
    auto& pl = processor.getPlayer();
    const bool sameItem = processor.getSelectedItemId() == item.id;

    if (! sameItem)
        selectFromUi (item);

    // While the DAW plays, the groove already follows it; otherwise toggle the audition clock.
    if (! processor.getHostState().isPlaying.load())
        pl.auditioning.store (sameItem ? ! pl.auditioning.load() : true);

    updateTransportButtons();
}

void GrooveVaultEditor::toggleFavourite (const gv::LibraryItem& item)
{
    processor.getLibrary().setFavourite (item.id, ! item.favourite);
    if (currentTab == Tab::Favourites || currentTab == Tab::Search) rebuildView();
    else list.refreshRows();
}

juce::File GrooveVaultEditor::renderToTemp (const gv::LibraryItem& item)
{
    auto pattern = processor.loadPatternWithFeel (item);
    if (pattern == nullptr)
        return {};

    const double exportBpm = processor.getExportBpm();
    auto file = gv::MidiExporter::tempFileFor (item.name, exportBpm);
   #if GV_MELODIC
    if (! gv::MidiExporter::writeToFile (*pattern, exportBpm, item.name, file))
   #else
    const auto table = processor.getOutputTable();
    if (! gv::MidiExporter::writeToFile (*pattern, exportBpm, item.name, file, &table))
   #endif
        return {};
    return file;
}

void GrooveVaultEditor::dragOut (const gv::LibraryItem& item, juce::Component* source)
{
    const auto file = renderToTemp (item);
    if (! file.existsAsFile())
        return;

    processor.getLibrary().notePlayed (item.id);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, source);
}

void GrooveVaultEditor::exportSelected()
{
    const auto* item = processor.getSelectedItem();
    if (item == nullptr)
        return;

    const auto exportBpm = processor.getExportBpm();
    const auto name = gv::MidiExporter::safeFileName (item->name, exportBpm);
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name);
    const auto itemId = item->id;

    chooser = std::make_unique<juce::FileChooser> ("Export MIDI", start, "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, itemId, exportBpm] (const juce::FileChooser& fc)
    {
        auto target = fc.getResult();
        const auto* it = processor.getLibrary().findItem (itemId);
        if (target == juce::File() || it == nullptr)
            return;
        if (! target.hasFileExtension ("mid"))
            target = target.withFileExtension ("mid");
       #if GV_MELODIC
        const std::array<int, 128>* remap = nullptr;
       #else
        const auto table = processor.getOutputTable();
        const auto* remap = &table;
       #endif
        if (auto pattern = processor.loadPatternWithFeel (*it))
            if (gv::MidiExporter::writeToFile (*pattern, exportBpm, it->name, target, remap))
                processor.getLibrary().notePlayed (itemId);
    });
}

void GrooveVaultEditor::showAbout()
{
    juce::String msg;
    msg << "GrooveVault " << flavourName() << "  v" << JucePlugin_VersionString << "\n"
        << "by Red Media\n\n";
   #if GV_MELODIC
    msg << "Bundled grooves: GrooveVault Melodic Pack, original chord and bass patterns made for this plugin.\n\n";
   #else
    msg << "Bundled grooves: Groove MIDI Dataset by Google Magenta (Gillick, Roberts, Engel, Eck, Bamman, 2019), "
           "licensed CC BY 4.0. https://magenta.tensorflow.org/datasets/groove\n"
           "Notes are remapped to General MIDI; loops are sliced from the original performances.\n\n"
           "Built-in kit: synthesised in code, no third-party samples.\n\n";
   #endif
    msg << "Made with JUCE 8. SQLite (public domain).";

    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "About GrooveVault", msg, "OK", this);
}

void GrooveVaultEditor::updateTransportButtons()
{
    const bool hostPlay = processor.getHostState().isPlaying.load();
    auto& pl = processor.getPlayer();

    if (processor.canControlDaw())
    {
        auditionButton.setEnabled (true);
        auditionButton.setButtonText (hostPlay ? "Stop DAW" : "Play DAW");
        auditionButton.setToggleState (hostPlay, juce::dontSendNotification);
        auditionButton.setTooltip ("Starts and stops the DAW's timeline; the groove plays along in sync.");
    }
    else if (hostPlay)
    {
        auditionButton.setButtonText (pl.followHost.load() ? "Playing with DAW" : "DAW playing");
        auditionButton.setEnabled (false);
        auditionButton.setToggleState (pl.followHost.load(), juce::dontSendNotification);
    }
    else
    {
        auditionButton.setEnabled (true);
        const bool on = pl.auditioning.load();
        auditionButton.setButtonText (on ? "Stop" : "Audition");
        auditionButton.setToggleState (on, juce::dontSendNotification);
    }
}

// --------------------------------------------------------------------- timer
void GrooveVaultEditor::timerCallback()
{
    auto& lib = processor.getLibrary();
    if (lib.getState() == gv::LibraryManager::State::Ready && seenLibraryGeneration != processor.libraryGeneration.load())
    {
        seenLibraryGeneration = processor.libraryGeneration.load();
        libraryLoaded();
    }
    else if (lib.getState() == gv::LibraryManager::State::Indexing)
    {
        repaint (listArea);
    }

    if (processor.searchGeneration.load() != seenSearchGeneration)
    {
        seenSearchGeneration = processor.searchGeneration.load();
        if (currentTab == Tab::Search) rebuildView();
    }

    const auto& hs = processor.getHostState();
    const bool   newHasHost = hs.hasHost.load();
    const bool   newPlaying = hs.isPlaying.load();
    const bool   newRec     = hs.isRecording.load();
    const double newBpm     = hs.bpm.load();
    const int    newNum     = juce::jmax (1, hs.timeSigNum.load());
    const int    newDen     = juce::jmax (1, hs.timeSigDen.load());
    const double ppq        = hs.ppqPosition.load();
    const double barStart   = hs.ppqLastBarStart.load();

    const double quartersPerBar = 4.0 * newNum / newDen;
    const int    newBar  = quartersPerBar > 0.0 ? (int) std::floor (barStart / quartersPerBar + 1.0e-6) + 1 : 1;
    const double newBeat = (ppq - barStart) * (newDen / 4.0) + 1.0;

    if (newHasHost != hasHost || newPlaying != isPlaying || newRec != isRecording
        || std::abs (newBpm - bpm) > 0.001 || newNum != sigNum || newDen != sigDen
        || newBar != bar || std::abs (newBeat - beatInBar) > 0.01)
    {
        const bool playChanged = newPlaying != isPlaying;
        hasHost = newHasHost; isPlaying = newPlaying; isRecording = newRec;
        bpm = newBpm; sigNum = newNum; sigDen = newDen;
        bar = newBar; beatInBar = newBeat;
        repaint (headerArea);
        if (playChanged) updateTransportButtons();
    }

    {
        const auto shownPort = dawLinkBox.getSelectedId() > 1 ? dawLinkBox.getText() : juce::String();
        if (shownPort != processor.getTransportPortName())
            rebuildDawLinkChoices();
    }

    if (processor.canControlDaw() != dawControlShown)
    {
        dawControlShown = processor.canControlDaw();
        updateTransportButtons();
    }

    // Keep the audition button honest (the processor can stop it when the DAW starts).
    const bool auditioning = processor.getPlayer().auditioning.load();
    if (! isPlaying && ! dawControlShown && auditionButton.getToggleState() != auditioning)
        updateTransportButtons();

    // Re-rank "For this BPM" when the tempo moves.
    if (currentTab == Tab::ForThisBpm && std::abs (rankingBpm() - lastRankBpm) > 0.5)
        rebuildView();

    const auto& pl = processor.getPlayer();
    list.setPlayingId (pl.isRunning.load() ? processor.getSelectedItemId() : 0);
    const double lp = pl.loopPosition.load();
    if (std::abs (lp - loopPos) > 0.002) { loopPos = lp; repaint (infoArea); }
}

// --------------------------------------------------------------------- paint
void GrooveVaultEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);

    // Header
    g.setColour (theme::panel);
    g.fillRect (headerArea);
    g.setColour (theme::accent);
    g.fillRect (headerArea.withTop (headerArea.getBottom() - 2));

    auto h = headerArea.reduced (16, 0);
    auto brand = h.removeFromLeft (200);
    g.setColour (theme::accent);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("RED MEDIA", brand.removeFromTop (headerArea.getHeight() / 2).withTrimmedBottom (1),
                juce::Justification::bottomLeft);
    g.setColour (theme::text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText (juce::String ("GrooveVault ") + flavourName(), brand.withTrimmedTop (-2), juce::Justification::topLeft);

    g.setFont (juce::FontOptions (16.0f));
    if (! hasHost)
    {
        g.setColour (theme::dimText);
        g.drawText ("No DAW transport (Standalone)", h.removeFromLeft (300), juce::Justification::centredLeft);
    }
    else
    {
        auto bpmText = juce::String (bpm, 2);
        bpmText = bpmText.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        g.setColour (theme::text);
        g.drawText ("Host: " + bpmText + " BPM  " + juce::String (sigNum) + "/" + juce::String (sigDen),
                    h.removeFromLeft (200), juce::Justification::centredLeft);

        auto st = h.removeFromLeft (80);
        g.setColour (isRecording ? theme::accent : isPlaying ? theme::playing : theme::dimText);
        g.fillEllipse (st.removeFromLeft (12).withSizeKeepingCentre (10, 10).toFloat());
        st.removeFromLeft (6);
        g.drawText (isRecording ? "REC" : isPlaying ? "PLAY" : "STOP", st, juce::Justification::centredLeft);

        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Bar " + juce::String (bar) + "  Beat " + juce::String (beatInBar, 1),
                    h.removeFromLeft (120), juce::Justification::centredLeft);
    }

    // Panels
    g.setColour (theme::panel);
    g.fillRect (sideArea);
    g.fillRect (footerArea);
    g.setColour (theme::dimText);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("v" JucePlugin_VersionString, getLocalBounds().removeFromBottom (16).reduced (8, 0),
                juce::Justification::centredRight);
    g.setColour (theme::panel);
    if (currentTab != Tab::Convert)
        g.fillRect (infoArea);

    if (currentTab == Tab::Convert)
        return;

    // Library status overlay
    auto& lib = processor.getLibrary();
    if (lib.getState() != gv::LibraryManager::State::Ready)
    {
        g.setColour (theme::panel);
        g.fillRect (listArea);
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (16.0f));
        if (lib.getState() == gv::LibraryManager::State::Failed)
            g.drawText ("Could not open the library database.", listArea, juce::Justification::centred);
        else
        {
            g.drawText ("Setting up the groove library (first run only)...  "
                            + juce::String (juce::roundToInt (lib.getProgress() * 100.0f)) + "%",
                        listArea, juce::Justification::centred);
            auto progressBar = listArea.withSizeKeepingCentre (300, 6).translated (0, 24);
            g.setColour (theme::panelHi);
            g.fillRect (progressBar);
            g.setColour (theme::accent);
            g.fillRect (progressBar.withWidth ((int) (progressBar.getWidth() * lib.getProgress())));
        }
    }

    // Selected groove info + loop position
    auto info = infoArea.reduced (12, 6).withTrimmedRight (160);
    if (const auto* item = processor.getSelectedItem())
    {
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (item->name, info.removeFromTop (20), juce::Justification::centredLeft, true);
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (juce::String (juce::roundToInt (item->bpm)) + " BPM original  |  " + item->timeSigText() + "  |  "
                        + juce::String (juce::roundToInt (item->bars)) + " bars  |  " + prettyStyle (item->style) + " "
                        + item->kind + "  |  " + item->source + " (" + item->licence + ")"
                        + (processor.getFeel() != gv::Feel::Normal ? "  |  playing " + gv::feelName (processor.getFeel()).toLowerCase() : juce::String()),
                    info.removeFromTop (18), juce::Justification::centredLeft, true);

        auto pos = info.removeFromTop (12).withTrimmedTop (4);
        g.setColour (theme::panelHi);
        g.fillRect (pos);
        if (processor.getPlayer().isRunning.load())
        {
            g.setColour (theme::accent);
            g.fillRect (pos.withWidth ((int) (pos.getWidth() * loopPos)));
        }
    }
    else
    {
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Pick a groove. Click to select, double-click or the play icon to audition, drag a row onto a track.",
                    info, juce::Justification::centredLeft, true);
    }

}

void GrooveVaultEditor::resized()
{
    processor.uiState.setProperty ("w", getWidth(), nullptr);
    processor.uiState.setProperty ("h", getHeight(), nullptr);

    auto area = getLocalBounds();
    headerArea = area.removeFromTop (58);
    {
        auto h = headerArea.reduced (12, 13);
        aboutButton.setBounds (h.removeFromRight (64));
        h.removeFromRight (8);
        auditionButton.setBounds (h.removeFromRight (130));
        h.removeFromRight (10);
        switchInstantToggle.setBounds (h.removeFromRight (130));
        followHostToggle.setBounds (h.removeFromRight (125));
    }

    area.removeFromBottom (16);
    footerArea = area.removeFromBottom (86).reduced (8, 4);
    {
        auto f = footerArea.reduced (12, 6);
        auto drag = f.removeFromRight (170);
        dragButton->setBounds (drag);
        f.removeFromRight (10);
        exportButton.setBounds (f.removeFromRight (90).withSizeKeepingCentre (90, 30));
        f.removeFromRight (16);

        auto row1 = f.removeFromTop (f.getHeight() / 2);
        auto row2 = f;
        outBuiltIn.setBounds (row1.removeFromLeft (130));
        outMidi.setBounds (row1.removeFromLeft (95));
        outBoth.setBounds (row1.removeFromLeft (70));
        row1.removeFromLeft (12);
        mapLabel.setBounds (row1.removeFromLeft (68));
        mapsButton.setBounds (row1.removeFromRight (70).reduced (0, 3));
        row1.removeFromRight (6);
        mapBox.setBounds (row1.reduced (0, 3));

        useHostTempoToggle.setBounds (row2.removeFromLeft (120));
        manualBpm.setBounds (row2.removeFromLeft (juce::jmin (200, row2.getWidth())));
        row2.removeFromLeft (8);
        dawLinkLabel.setBounds (row2.removeFromLeft (juce::jmin (112, row2.getWidth())));
        dawLinkBox.setBounds (row2.reduced (0, 3));
    }

    sideArea = area.removeFromLeft (170).reduced (8, 8);
    {
        auto s = sideArea.reduced (8, 8);
        for (auto* b : { &tabForBpm, &tabLibrary, &tabFavourites, &tabSearch, &tabConvert, &tabMostPlayed, &tabHistory, &tabConverted })
        {
            if (! b->isVisible()) continue;
            b->setBounds (s.removeFromTop (32));
            s.removeFromTop (4);
        }
    }

    mainArea = area.reduced (8, 8);
    layoutMain();
    if (mapEditor != nullptr) mapEditor->setBounds (getLocalBounds().reduced (40, 30));
}

void GrooveVaultEditor::layoutMain()
{
    const bool convert = currentTab == Tab::Convert;
    for (juce::Component* c : { (juce::Component*) &search, (juce::Component*) &styleBox, (juce::Component*) &sigBox,
                                (juce::Component*) &kindBox, (juce::Component*) &barsBox, (juce::Component*) &sourceBox })
        c->setVisible (! convert);
    list.setVisible (! convert && processor.getLibrary().getState() == gv::LibraryManager::State::Ready);
    exportButton.setVisible (! convert);   // the convert page has its own Export and DRAG
    dragButton->setVisible (! convert);
    if (convertPanel != nullptr)
    {
        convertPanel->setVisible (convert);
        convertPanel->setBounds (mainArea);
    }

    auto main = mainArea;
    filterArea = main.removeFromTop (30);
    {
        auto fr = filterArea;
        search.setBounds (fr.removeFromLeft (juce::jmax (160, fr.getWidth() - 5 * 118)));
        for (auto* c : { &styleBox, &sigBox, &kindBox, &barsBox, &sourceBox })
        {
            fr.removeFromLeft (6);
            c->setBounds (fr.removeFromLeft (112));
        }
    }
    main.removeFromTop (6);
    if (searchPanel != nullptr)
    {
        searchPanel->setVisible (currentTab == Tab::Search);
        if (currentTab == Tab::Search)
        {
            const int h = juce::jlimit (190, gv::SearchPanel::preferredHeight, (int) (main.getHeight() * 0.5));
            searchPanel->setBounds (main.removeFromTop (h));
            main.removeFromTop (6);
        }
    }
    infoArea = main.removeFromBottom (62);
    feelBox.setVisible (! convert);
    feelBox.setBounds (infoArea.withTrimmedRight (12).removeFromRight (150).withSizeKeepingCentre (150, 28));
    main.removeFromBottom (6);
    listArea = main;
    list.setBounds (listArea);
}

void GrooveVaultEditor::rebuildDawLinkChoices()
{
    dawLinkBox.clear (juce::dontSendNotification);
    dawLinkBox.addItem ("Off (plugin's own clock)", 1);
    int id = 2;
    for (auto& n : processor.getMidiOutputNames())
        dawLinkBox.addItem (n, id++);
    const auto current = processor.getTransportPortName();
    if (current.isEmpty()) dawLinkBox.setSelectedId (1, juce::dontSendNotification);
    else dawLinkBox.setText (current, juce::dontSendNotification);
}

// ------------------------------------------------------------- drum maps
void GrooveVaultEditor::rebuildMapChoices()
{
    mapBox.clear (juce::dontSendNotification);
    int id = 1;
    for (auto& m : processor.getDrumMaps().getMaps())
        mapBox.addItem (m.name, id++);
    mapBox.setText (processor.getOutputMapName(), juce::dontSendNotification);
}

void GrooveVaultEditor::showMapsMenu()
{
    auto& maps = processor.getDrumMaps();
    const auto current = processor.getOutputMapName();
    const bool builtIn = maps.isBuiltIn (current);

    juce::PopupMenu m;
    m.addItem (1, "Import map file... (.gvmap, Cubase .drm, .txt/.csv note list)");
    m.addItem (2, "New custom map...");
    m.addItem (3, builtIn ? "Copy \"" + current + "\" to a custom map..." : "Edit \"" + current + "\"...");
    m.addItem (4, "Delete \"" + current + "\"", ! builtIn);
    m.addSeparator();
    m.addItem (5, "Open maps folder");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mapsButton), [this, current, builtIn] (int r)
    {
        auto& lib = processor.getDrumMaps();
        if (r == 1)
        {
            chooser = std::make_unique<juce::FileChooser> ("Import a drum map",
                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.gvmap;*.drm;*.txt;*.csv");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) importMapFile (fc.getResult()); });
        }
        else if (r == 2)
        {
            openMapEditor (gv::DrumMap::generalMidi(), true);   // start from GM, change what differs
        }
        else if (r == 3)
        {
            if (auto* found = lib.find (current))
            {
                auto copy = *found;
                if (builtIn) copy.name = current + " (custom)";
                openMapEditor (copy, false);
            }
        }
        else if (r == 4)
        {
            lib.remove (current);
            processor.setOutputMap ("General MIDI");
            rebuildMapChoices();
            if (convertPanel != nullptr) convertPanel->refresh();
        }
        else if (r == 5)
        {
            gv::DrumMapLibrary::getFolder().createDirectory();
            gv::DrumMapLibrary::getFolder().startAsProcess();
        }
    });
}

void GrooveVaultEditor::importMapFile (const juce::File& f)
{
    juce::String message;
    const auto name = processor.getDrumMaps().importFile (f, message);
    if (name.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import that map", message, "OK", this);
        return;
    }

    processor.setOutputMap (name);
    rebuildMapChoices();
    if (convertPanel != nullptr)
    {
        convertPanel->refresh();
        convertPanel->setStatus ("Imported map \"" + name + "\". " + message + " Use Maps... > Edit to check it.");
    }
    if (message.isNotEmpty() && currentTab != Tab::Convert)
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Map imported: " + name,
                                                message + "\nUse Maps... > Edit to check or finish it.", "OK", this);
}

void GrooveVaultEditor::openMapEditor (const gv::DrumMap& start, bool isNew)
{
    mapEditor = std::make_unique<gv::MapEditor>();
    mapEditor->nameIsTaken = [this] (const juce::String& n) { return processor.getDrumMaps().isBuiltIn (n); };
    mapEditor->onCancel = [this] { closeMapEditor(); };
    mapEditor->onSave = [this] (const gv::DrumMap& m)
    {
        if (processor.getDrumMaps().save (m))
        {
            processor.setOutputMap (m.name);
            rebuildMapChoices();
            if (convertPanel != nullptr)
            {
                convertPanel->refresh();
                convertPanel->setStatus ("Saved map \"" + m.name + "\" to " + gv::DrumMapLibrary::getFolder().getFullPathName());
            }
        }
        closeMapEditor();
    };
    addAndMakeVisible (*mapEditor);
    mapEditor->setBounds (getLocalBounds().reduced (40, 30));
    mapEditor->edit (start, isNew);
}

void GrooveVaultEditor::closeMapEditor()
{
    // Called from the editor's own button callback, so delete it asynchronously.
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<GrooveVaultEditor> (this)]
    {
        if (safe != nullptr) safe->mapEditor.reset();
    });
    if (mapEditor != nullptr) mapEditor->setVisible (false);
}

// ------------------------------------------------------------- converter
void GrooveVaultEditor::dragConverted (juce::Component* source)
{
    auto& conv = processor.getConverter();
    auto pattern = conv.buildPattern();
    if (pattern == nullptr) return;

    const double exportBpm = processor.getExportBpm();
    const auto table = processor.getOutputTable();
    auto file = gv::MidiExporter::tempFileFor (conv.getName() + " " + processor.getOutputMapName(), exportBpm);
    if (! gv::MidiExporter::writeToFile (*pattern, exportBpm, conv.getName(), file, &table))
        return;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, source);
}

void GrooveVaultEditor::exportConverted()
{
    auto& conv = processor.getConverter();
    if (! conv.isLoaded()) return;

    const auto exportBpm = processor.getExportBpm();
    const auto start = (conv.getSourceFile().existsAsFile() ? conv.getSourceFile().getParentDirectory()
                                                            : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory))
                           .getChildFile (gv::MidiExporter::safeFileName (conv.getName() + " " + processor.getOutputMapName(), exportBpm));

    chooser = std::make_unique<juce::FileChooser> ("Export converted MIDI", start, "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, exportBpm] (const juce::FileChooser& fc)
    {
        auto target = fc.getResult();
        if (target == juce::File()) return;
        if (! target.hasFileExtension ("mid")) target = target.withFileExtension ("mid");
        auto pattern = processor.getConverter().buildPattern();
        const auto table = processor.getOutputTable();
        if (pattern != nullptr && gv::MidiExporter::writeToFile (*pattern, exportBpm, processor.getConverter().getName(), target, &table))
            if (convertPanel != nullptr) convertPanel->setStatus ("Exported " + target.getFullPathName());
    });
}

// ------------------------------------------------------------- file drops
bool GrooveVaultEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
   #if GV_MELODIC
    juce::ignoreUnused (files);
    return false;
   #else
    for (auto& f : files)
    {
        const juce::File file (f);
        if (file.hasFileExtension ("mid;midi;gvmap;drm;txt;csv"))
            return true;
    }
    return false;
   #endif
}

void GrooveVaultEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
    {
        const juce::File file (f);
        if (file.hasFileExtension ("mid;midi") && currentTab == Tab::Search && searchPanel != nullptr)
        {
            searchPanel->loadClip (file);
            return;
        }
        if (file.hasFileExtension ("mid;midi"))
        {
            setTab (Tab::Convert);
            if (convertPanel != nullptr) convertPanel->loadClip (file);
            return;
        }
        if (file.hasFileExtension ("gvmap;drm;txt;csv"))
        {
            importMapFile (file);
            return;
        }
    }
}
