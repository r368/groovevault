#include "PluginEditor.h"
#include "export/MidiExporter.h"
#include "export/AudioExporter.h"
#include "library/Recommender.h"
#include "library/UserImport.h"
#include <cmath>
#include <set>

namespace theme = gv::theme;

namespace
{
    constexpr const char* allLabel = "All";
    const char* flavourName()  { return GV_MELODIC ? "Melodic" : "Drums"; }
    const char* builtInLabel() { return GV_MELODIC ? "Built-in synth" : "Built-in kit"; }
    constexpr int manageMapsId = 10000;

    juce::String prettyStyle (const juce::String& s) { return s.substring (0, 1).toUpperCase() + s.substring (1); }

    juce::String bpmText (double b)
    {
        auto t = juce::String (b, 2);
        return t.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    }

    // ---------------------------------------------------------------- settings popover
    class SettingsContent final : public juce::Component
    {
    public:
        explicit SettingsContent (GrooveVaultProcessor& p) : processor (p)
        {
            addAndMakeVisible (useHost);
            useHost.setToggleState (processor.getPlayer().useHostTempo.load(), juce::dontSendNotification);
            useHost.onClick = [this] { processor.getPlayer().useHostTempo.store (useHost.getToggleState()); };

            addAndMakeVisible (manual);
            manual.setSliderStyle (juce::Slider::LinearHorizontal);
            manual.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 24);
            manual.setRange (40.0, 240.0, 1.0);
            manual.setTextValueSuffix (" bpm");
            manual.setValue (processor.getPlayer().manualBpm.load(), juce::dontSendNotification);
            manual.onValueChange = [this] { processor.getPlayer().manualBpm.store (manual.getValue()); };

           #if ! GV_MELODIC
            addAndMakeVisible (repeats);
            const int r = (int) processor.uiState.getProperty ("audioRepeats", 1);
            repeats.setSelected (r >= 4 ? 2 : r >= 2 ? 1 : 0);
            repeats.onChange = [this] (int i) { processor.uiState.setProperty ("audioRepeats", i == 2 ? 4 : i == 1 ? 2 : 1, nullptr); };
           #endif

            addAndMakeVisible (openFolder);
            openFolder.getProperties().set ("icon", (int) theme::Icon::Folder);
            openFolder.onClick = [] { gv::LibraryManager::getRootDir().startAsProcess(); };

            setSize (320, GV_MELODIC ? 196 : 252);
        }

        void paint (juce::Graphics& g) override
        {
            for (auto& [text, r] : labels)
                theme::drawSectionLabel (g, text, r);
            g.setColour (theme::text3);
            g.setFont (theme::ui (11.5f));
            g.drawText ("Used when the DAW is stopped.", hintArea, juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            labels.clear();
            auto r = getLocalBounds().reduced (16, 14);
            auto section = [&] (const juce::String& t) { labels.push_back ({ t, r.removeFromTop (16) }); r.removeFromTop (4); };

            section ("Audition tempo");
            useHost.setBounds (r.removeFromTop (24));
            r.removeFromTop (6);
            manual.setBounds (r.removeFromTop (28));
            hintArea = r.removeFromTop (18);
            r.removeFromTop (12);
           #if ! GV_MELODIC
            section ("Audio drag length");
            repeats.setBounds (r.removeFromTop (28));
            r.removeFromTop (14);
           #endif
            openFolder.setBounds (r.removeFromTop (28));
        }

    private:
        GrooveVaultProcessor& processor;
        juce::ToggleButton useHost { "Follow the DAW's tempo" };
        juce::Slider manual;
        gv::Segmented repeats { { "1 loop", "2 loops", "4 loops" } };
        juce::TextButton openFolder { "Open library folder" };
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> labels;
        juce::Rectangle<int> hintArea;
    };
}

// ------------------------------------------------------------------- Editor
GrooveVaultEditor::GrooveVaultEditor (GrooveVaultProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    // Header
    addAndMakeVisible (settingsButton);
    gv::makeIconButton (settingsButton, theme::Icon::Settings, "Settings: audition tempo, library folder");
    settingsButton.onClick = [this] { showSettings(); };
    addAndMakeVisible (aboutButton);
    gv::makeIconButton (aboutButton, theme::Icon::Info, "About GrooveVault");
    aboutButton.onClick = [this] { showAbout(); };

    // Tabs
    addAndMakeVisible (tabs);
    tabs.addTab ("For this tempo", (int) Tab::ForThisBpm);
    tabs.addTab ("Library", (int) Tab::Library);
    tabs.addTab ("Favourites", (int) Tab::Favourites);
   #if ! GV_MELODIC
    tabs.addTab ("Find by pattern", (int) Tab::Search);
    tabs.addTab ("Convert MIDI", (int) Tab::Convert);
    tabs.addTab ("Kit", (int) Tab::Kit);
   #endif
    tabs.addTab ("Most played", (int) Tab::MostPlayed);
    tabs.addTab ("History", (int) Tab::History);
    tabs.setCurrent ((int) Tab::ForThisBpm);
    tabs.onSelect = [this] (int id) { setTab ((Tab) id); };

    addAndMakeVisible (importButton);
    importButton.getProperties().set ("icon", (int) theme::Icon::Import);
    importButton.setTooltip ("Bring in your own MIDI beats (files or a whole folder)");
    importButton.onClick = [this] { showImportMenu(); };

    // Sidebar
    addAndMakeVisible (search);
    search.setIndents (10, 0);
    search.setJustification (juce::Justification::centredLeft);
    search.setFont (juce::Font (theme::ui (13.0f)));
    search.setTextToShowWhenEmpty ("Name, style or tag", theme::text3);
    search.onTextChange = [this] { rebuildView(); saveUiState(); };

    for (auto* e : { &bpmMin, &bpmMax })
    {
        addAndMakeVisible (e);
        e->setInputRestrictions (3, "0123456789");
        e->setJustification (juce::Justification::centred);
        e->setFont (juce::Font (theme::mono (13.0f)));
        e->onTextChange = [this] { rebuildView(); saveUiState(); };
    }
    bpmMin.setTextToShowWhenEmpty ("min", theme::text3);
    bpmMax.setTextToShowWhenEmpty ("max", theme::text3);
    bpmMin.setTooltip ("Lowest tempo to show (BPM). Leave empty for no limit.");
    bpmMax.setTooltip ("Highest tempo to show (BPM). Leave empty for no limit.");
    addAndMakeVisible (bpmHalfDouble);
    bpmHalfDouble.setClickingTogglesState (true);
    bpmHalfDouble.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xc2\xbd / 2\xc3\x97")));
    bpmHalfDouble.getProperties().set ("mono", true);
    bpmHalfDouble.setTooltip ("Also show grooves at half or double the range (a 70 BPM groove counts for 140).");
    bpmHalfDouble.onClick = [this] { rebuildView(); saveUiState(); };

    for (auto* c : { &styleBox, &sigBox, &kindBox, &barsBox, &sourceBox })
    {
        addAndMakeVisible (c);
        c->onChange = [this] { if (! restoring) { rebuildView(); saveUiState(); } };
    }
    styleBox.setTooltip ("Style");  sigBox.setTooltip (GV_MELODIC ? "Key" : "Time signature");
    kindBox.setTooltip ("Type");    barsBox.setTooltip ("Length in bars");  sourceBox.setTooltip ("Where it came from");

    addAndMakeVisible (clearFilters);
    clearFilters.getProperties().set ("ghost", true);
    clearFilters.setTooltip ("Clear every filter");
    clearFilters.onClick = [this]
    {
        restoring = true;
        search.clear(); bpmMin.clear(); bpmMax.clear();
        bpmHalfDouble.setToggleState (false, juce::dontSendNotification);
        for (auto* c : { &styleBox, &sigBox, &kindBox, &barsBox, &sourceBox }) c->setSelectedId (1, juce::dontSendNotification);
        restoring = false;
        rebuildView();
        saveUiState();
    };

    addAndMakeVisible (feelSeg);
    feelSeg.setTooltip ("Half-time stretches the groove to twice as long, double-time squeezes it to half. "
                        "Applies to playback, drag and export.");
    feelSeg.onChange = [this] (int i) { processor.setFeel ((gv::Feel) i); updateBottomStrip(); };
    showFeel();

    addAndMakeVisible (followHostToggle);
    followHostToggle.setToggleState (processor.getPlayer().followHost.load(), juce::dontSendNotification);
    followHostToggle.setTooltip ("When the DAW plays, the selected groove plays along in time.");
    followHostToggle.onClick = [this] { processor.getPlayer().followHost.store (followHostToggle.getToggleState()); };

    addAndMakeVisible (switchInstantToggle);
    switchInstantToggle.setToggleState (processor.getPlayer().switchInstantly.load(), juce::dontSendNotification);
    switchInstantToggle.setTooltip ("Off: a new pick starts on the next bar. On: it switches straight away.");
    switchInstantToggle.onClick = [this] { processor.getPlayer().switchInstantly.store (switchInstantToggle.getToggleState()); };

    // List
    addChildComponent (list);   // shown once the library is ready
    list.onSelect          = [this] (const gv::LibraryItem& it) { selectFromUi (it); };
    list.onPlay            = [this] (const gv::LibraryItem& it) { playFromUi (it); };
    list.onToggleFavourite = [this] (const gv::LibraryItem& it) { toggleFavourite (it); };
    list.onDragOut         = [this] (const gv::LibraryItem& it, juce::Component* src) { dragOut (it, src); };
    list.onSortChanged     = [this] { rebuildView(); saveUiState(); };
    list.badgeFor = [this] (const gv::LibraryItem& it) -> juce::String
    {
        if (currentTab != Tab::Search) return {};
        auto m = searchMatch.find (it.id);
        if (m == searchMatch.end()) return {};
        juce::String s (juce::roundToInt (m->second.first * 100.0f));
        s << "%";
        if (m->second.second == gv::Feel::Half)   s << " 1/2x";
        if (m->second.second == gv::Feel::Double) s << " 2x";
        return s;
    };

    // Bottom strip
    addAndMakeVisible (playButton);
    playButton.setTooltip ("Play / stop the selected groove (space bar too)");
    playButton.onClick = [this]
    {
        if (auto* item = processor.getSelectedItem()) playFromUi (*item);
    };
    addAndMakeVisible (preview);
    addAndMakeVisible (dragTarget);
    dragTarget.setTooltip ("Press here and drag onto a track in your DAW");
    dragTarget.onDrag = [this] (juce::Component* src)
    {
        if (auto* item = processor.getSelectedItem()) dragOut (*item, src);
    };
   #if ! GV_MELODIC
    addAndMakeVisible (dragKind);
    dragKind.fontSize = 11.5f;
    dragKind.setTooltip ("MIDI: the notes, mapped for your drum map. Audio: a WAV of the kit playing it (your samples included).");
    dragKind.setSelected ((bool) processor.uiState.getProperty ("dragAudio", false) ? 1 : 0);
    dragKind.onChange = [this] (int i) { processor.uiState.setProperty ("dragAudio", i == 1, nullptr); updateBottomStrip(); };
   #endif
    addAndMakeVisible (exportButton);
    gv::makeIconButton (exportButton, theme::Icon::DragOut, "Save the selected groove as a file");
    exportButton.setButtonText ("Save");
    exportButton.onClick = [this] { exportSelected(); };

    // Footer: output
    addAndMakeVisible (outputSeg);
    outputSeg.setOptions ({ builtInLabel(), "MIDI out", "Both" });
    outputSeg.setSelected (processor.outputMode.load());
    outputSeg.setTooltip ("Built-in: hear it here. MIDI out: send the notes to another track (see README for Ableton). Both: both.");
    outputSeg.onChange = [this] (int i) { processor.outputMode.store (i); };

    // Footer: DAW transport link
    addAndMakeVisible (dawLinkBox);
    dawLinkBox.getProperties().set ("caption", "DAW link");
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

    addAndMakeVisible (playDawButton);
    playDawButton.getProperties().set ("icon", (int) theme::Icon::Play);
    playDawButton.onClick = [this] { processor.requestDawPlay (! processor.getHostState().isPlaying.load()); };

   #if ! GV_MELODIC
    addAndMakeVisible (mapBox);
    mapBox.getProperties().set ("caption", "Drum map");
    mapBox.setTooltip ("The drum VST your MIDI goes to. Applies to MIDI out, drag and save.");
    mapBox.onChange = [this]
    {
        if (mapBox.getSelectedId() == manageMapsId)
        {
            mapBox.setText (processor.getOutputMapName(), juce::dontSendNotification);
            showMapsMenu();
            return;
        }
        if (mapBox.getSelectedId() <= 0) return;
        processor.setOutputMap (mapBox.getText());
        if (convertPanel != nullptr) convertPanel->refresh();
    };
    rebuildMapChoices();

    convertPanel = std::make_unique<gv::ConvertPanel> (processor);
    addChildComponent (*convertPanel);
    convertPanel->onDragOut = [this] (juce::Component* src) { dragConverted (src); };
    convertPanel->onExport  = [this] { exportConverted(); };
    convertPanel->onSavedToLibrary = [this] (juce::int64) { rebuildFilterChoices(); restoreUiState(); rebuildView(); };

    searchPanel = std::make_unique<gv::SearchPanel> (processor);
    addChildComponent (*searchPanel);
    searchPanel->onQueryChanged = [this] { rebuildView(); };

    kitPanel = std::make_unique<gv::KitPanel> (processor);
    addChildComponent (*kitPanel);
    kitPanel->onKitChanged = [this] { repaint (footerArea); };
   #endif

    setResizable (true, true);
    setResizeLimits (920, 660, 2400, 1600);
    setSize (juce::jmax (1040, (int) processor.uiState.getProperty ("w", 1040)),
             juce::jmax (660, (int) processor.uiState.getProperty ("h", 660)));
    setWantsKeyboardFocus (true);

    sendLookAndFeelChange();   // panels made above build their text boxes with the theme
    updateTransportButtons();
    updateBottomStrip();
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
    rebuildView();
    list.setSelectedId (processor.getSelectedItemId(), true);
    if (convertPanel != nullptr) { rebuildMapChoices(); convertPanel->refresh(); }
    if (searchPanel != nullptr) searchPanel->refreshMaps();
    layoutMain();
    updateBottomStrip();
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

    auto fill = [] (juce::ComboBox& box, const std::set<juce::String>& values, bool pretty)
    {
        box.clear (juce::dontSendNotification);
        box.addItem (allLabel, 1);
        int id = 2;
        for (auto& v : values)
            if (v.isNotEmpty())
                box.addItem (pretty ? prettyStyle (v) : v, id++);
        box.setSelectedId (1, juce::dontSendNotification);
    };

    fill (styleBox, styles, true);
    fill (sigBox, sigs, false);
    fill (kindBox, kinds, true);
    fill (sourceBox, srcs, false);

    barsBox.clear (juce::dontSendNotification);
    barsBox.addItem (allLabel, 1);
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

bool GrooveVaultEditor::passesBpmRange (double b) const
{
    const auto loText = bpmMin.getText().trim(), hiText = bpmMax.getText().trim();
    if (loText.isEmpty() && hiText.isEmpty()) return true;
    double lo = loText.isEmpty() ? 0.0 : loText.getDoubleValue();
    double hi = hiText.isEmpty() ? 1000.0 : hiText.getDoubleValue();
    if (hi < lo) std::swap (lo, hi);
    auto in = [lo, hi] (double v) { return v >= lo - 0.5 && v <= hi + 0.5; };
    if (in (b)) return true;
    return bpmHalfDouble.getToggleState() && (in (b * 2.0) || in (b * 0.5));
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
        if (currentTab == Tab::Favourites && ! it.favourite)          continue;
        if (currentTab == Tab::MostPlayed && it.playCount <= 0)       continue;
        if (currentTab == Tab::History    && it.lastPlayed <= 0)      continue;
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
        if (! passesBpmRange (it.bpm)) continue;
        if (! tokens.isEmpty())
        {
            const auto hay = (it.name + " " + it.tags + " " + it.style + " " + it.kind + " " + it.source).toLowerCase();
            bool all = true;
            for (auto& tkn : tokens)
                if (! hay.contains (tkn)) { all = false; break; }
            if (! all) continue;
        }
        view.push_back (&it);
    }

    updateTabCounts();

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
    else if (currentTab == Tab::MostPlayed)
    {
        std::stable_sort (view.begin(), view.end(), [] (auto* a, auto* b) { return a->playCount > b->playCount; });
        if (view.size() > 100) view.resize (100);
    }
    else if (currentTab == Tab::History)
    {
        std::stable_sort (view.begin(), view.end(), [] (auto* a, auto* b) { return a->lastPlayed > b->lastPlayed; });
        if (view.size() > 200) view.resize (200);
    }

    gv::GrooveList::applySort (view, list.sort, list.sortDescending);

    list.setEmptyText (currentTab == Tab::Favourites ? "No favourites here yet. Click the star on any groove to keep it."
                     : currentTab == Tab::MostPlayed ? "Grooves you play or drag most will show up here."
                     : currentTab == Tab::History    ? "Grooves you've played or dragged, newest first, will show up here."
                                                     : "Nothing matches these filters. Try a wider tempo range or press Clear.");

    lastRankBpm = rankingBpm();
    list.setItems (std::move (view));
    list.setSelectedId (processor.getSelectedItemId(), false);
}

void GrooveVaultEditor::updateTabCounts()
{
    int all = 0, favs = 0, played = 0, history = 0;
    for (auto& it : processor.getLibrary().getItems())
    {
        ++all;
        if (it.favourite) ++favs;
        if (it.playCount > 0) ++played;
        if (it.lastPlayed > 0) ++history;
    }
    tabs.setCount ((int) Tab::Library, all);
    tabs.setCount ((int) Tab::Favourites, favs);
    tabs.setCount ((int) Tab::MostPlayed, juce::jmin (100, played));
    tabs.setCount ((int) Tab::History, juce::jmin (200, history));
}

void GrooveVaultEditor::runSearch (const std::vector<const gv::LibraryItem*>& filtered)
{
    auto& gs = processor.getGrooveSearch();
    if (! gs.hasIndex())
        processor.startSearchIndexing();

    searchShown.clear();
    searchMatch.clear();
    if (! gs.isIndexing())
    {
        const auto results = gs.search (processor.searchQuery, filtered, processor.searchHalfDouble, rankingBpm());
        searchShown.reserve (results.size());
        for (auto& r : results)
        {
            searchShown.push_back (*r.item);
            searchMatch[r.item->id] = { r.score, r.feel };
        }
        if (searchPanel != nullptr)
            searchPanel->setResultCount (processor.searchQuery.isEmpty() ? -1 : (int) results.size());
    }

    std::vector<const gv::LibraryItem*> view;
    for (auto& it : searchShown) view.push_back (&it);
    list.setEmptyText (gs.isIndexing() ? "Reading the library for pattern search..."
                                       : processor.searchQuery.isEmpty() ? "Put kicks and snares on the grid above (or capture a clip) to find grooves like it."
                                                                         : "No matches. Try fewer hits or a wider tempo range.");
    lastRankBpm = rankingBpm();
    list.setItems (std::move (view));
    list.setSelectedId (processor.getSelectedItemId(), false);
}

void GrooveVaultEditor::showFeel()
{
    feelSeg.setSelected ((int) processor.getFeel());
}

void GrooveVaultEditor::setTab (Tab t)
{
    currentTab = t;
    tabs.setCurrent ((int) t);
    layoutMain();
    if (showsList()) rebuildView();
    saveUiState();
    repaint();
}

void GrooveVaultEditor::saveUiState()
{
    if (restoring) return;
    auto& ui = processor.uiState;
    ui.setProperty ("tab", (int) currentTab, nullptr);
    ui.setProperty ("search", search.getText(), nullptr);
    ui.setProperty ("bpmMin", bpmMin.getText(), nullptr);
    ui.setProperty ("bpmMax", bpmMax.getText(), nullptr);
    ui.setProperty ("bpmHD", bpmHalfDouble.getToggleState(), nullptr);
    ui.setProperty ("style", styleBox.getSelectedId() > 1 ? styleBox.getText() : juce::String(), nullptr);
    ui.setProperty ("sig", sigBox.getSelectedId() > 1 ? sigBox.getText() : juce::String(), nullptr);
    ui.setProperty ("kind", kindBox.getSelectedId() > 1 ? kindBox.getText() : juce::String(), nullptr);
    ui.setProperty ("bars", barsBox.getSelectedId(), nullptr);
    ui.setProperty ("source", sourceBox.getSelectedId() > 1 ? sourceBox.getText() : juce::String(), nullptr);
    ui.setProperty ("sort", (int) list.sort, nullptr);
    ui.setProperty ("sortDesc", list.sortDescending, nullptr);
}

void GrooveVaultEditor::restoreUiState()
{
    const juce::ScopedValueSetter<bool> svs (restoring, true);
    auto& ui = processor.uiState;
    auto pick = [] (juce::ComboBox& box, const juce::String& text)
    {
        for (int i = 0; i < box.getNumItems(); ++i)
            if (text.isNotEmpty() && box.getItemText (i) == text)
                return box.setSelectedItemIndex (i, juce::dontSendNotification);
    };
    search.setText (ui.getProperty ("search").toString(), false);
    bpmMin.setText (ui.getProperty ("bpmMin").toString(), false);
    bpmMax.setText (ui.getProperty ("bpmMax").toString(), false);
    bpmHalfDouble.setToggleState ((bool) ui.getProperty ("bpmHD", false), juce::dontSendNotification);
    pick (styleBox, ui.getProperty ("style").toString());
    pick (sigBox, ui.getProperty ("sig").toString());
    pick (kindBox, ui.getProperty ("kind").toString());
    pick (sourceBox, ui.getProperty ("source").toString());
    barsBox.setSelectedId (juce::jlimit (1, 6, (int) ui.getProperty ("bars", 1)), juce::dontSendNotification);
    list.sort = (gv::GrooveList::Sort) juce::jlimit (0, 5, (int) ui.getProperty ("sort", 0));
    list.sortDescending = (bool) ui.getProperty ("sortDesc", false);

    auto t = (Tab) juce::jlimit (0, 7, (int) ui.getProperty ("tab", 0));
    if (GV_MELODIC && (t == Tab::Convert || t == Tab::Search || t == Tab::Kit)) t = Tab::ForThisBpm;
    currentTab = t;
    tabs.setCurrent ((int) t);
}

// ------------------------------------------------------------- interactions
void GrooveVaultEditor::selectFromUi (const gv::LibraryItem& item)
{
    // A pattern-search result plays at the feel it matched at (half-time, double-time).
    if (currentTab == Tab::Search)
        if (auto f = searchMatch.find (item.id); f != searchMatch.end() && f->second.second != processor.getFeel())
        {
            processor.setFeel (f->second.second);
            showFeel();
        }
    processor.selectItem (item.id);
    updateBottomStrip();
}

void GrooveVaultEditor::playFromUi (const gv::LibraryItem& item)
{
    auto& pl = processor.getPlayer();
    const bool sameItem = processor.getSelectedItemId() == item.id;

    if (! sameItem)
        selectFromUi (item);

    // While the DAW plays, the groove already follows it; otherwise toggle the audition clock.
    if (! processor.getHostState().isPlaying.load())
    {
        const bool start = sameItem ? ! pl.auditioning.load() : true;
        pl.auditioning.store (start);
        if (start) processor.getLibrary().notePlayed (item.id);
    }
    updateTransportButtons();
}

void GrooveVaultEditor::toggleFavourite (const gv::LibraryItem& item)
{
    processor.getLibrary().setFavourite (item.id, ! item.favourite);
    if (currentTab == Tab::Favourites) rebuildView();
    else
    {
        if (currentTab == Tab::Search)   // the rows are copies
            for (auto& s : searchShown) if (s.id == item.id) s.favourite = ! s.favourite;
        list.refreshRows();
        updateTabCounts();
    }
}

bool GrooveVaultEditor::dragAsAudio() const
{
    return ! GV_MELODIC && dragKind.getSelected() == 1;
}

juce::File GrooveVaultEditor::renderToTemp (const gv::LibraryItem& item, bool audio)
{
    auto pattern = processor.loadPatternWithFeel (item);
    if (pattern == nullptr)
        return {};

    const double exportBpm = processor.getExportBpm();
   #if GV_MELODIC
    juce::ignoreUnused (audio);
    auto file = gv::MidiExporter::tempFileFor (item.name, exportBpm);
    if (! gv::MidiExporter::writeToFile (*pattern, exportBpm, item.name, file))
        return {};
   #else
    if (audio)
    {
        auto file = gv::AudioExporter::tempFileFor (item.name, exportBpm);
        const int repeats = juce::jlimit (1, 4, (int) processor.uiState.getProperty ("audioRepeats", 1));
        if (! gv::AudioExporter::renderToWav (*pattern, exportBpm, processor.getKit(), file, repeats))
            return {};
        return file;
    }
    auto file = gv::MidiExporter::tempFileFor (item.name, exportBpm);
    const auto table = processor.getOutputTable();
    if (! gv::MidiExporter::writeToFile (*pattern, exportBpm, item.name, file, &table))
        return {};
   #endif
    return file;
}

void GrooveVaultEditor::dragOut (const gv::LibraryItem& item, juce::Component* source)
{
    const auto file = renderToTemp (item, dragAsAudio());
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

    const bool audio = dragAsAudio();
    const auto exportBpm = processor.getExportBpm();
    auto name = gv::MidiExporter::safeFileName (item->name, exportBpm);
    if (audio) name = juce::File::createLegalFileName (juce::File (name).getFileNameWithoutExtension()) + ".wav";
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name);
    const auto itemId = item->id;

    chooser = std::make_unique<juce::FileChooser> (audio ? "Save audio" : "Save MIDI", start, audio ? "*.wav" : "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, itemId, exportBpm, audio] (const juce::FileChooser& fc)
    {
        auto target = fc.getResult();
        const auto* it = processor.getLibrary().findItem (itemId);
        if (target == juce::File() || it == nullptr)
            return;
        auto pattern = processor.loadPatternWithFeel (*it);
        if (pattern == nullptr) return;

        bool ok = false;
       #if GV_MELODIC
        juce::ignoreUnused (audio);
        target = target.withFileExtension ("mid");
        ok = gv::MidiExporter::writeToFile (*pattern, exportBpm, it->name, target, nullptr);
       #else
        if (audio)
        {
            target = target.withFileExtension ("wav");
            ok = gv::AudioExporter::renderToWav (*pattern, exportBpm, processor.getKit(), target,
                                                 juce::jlimit (1, 4, (int) processor.uiState.getProperty ("audioRepeats", 1)));
        }
        else
        {
            target = target.withFileExtension ("mid");
            const auto table = processor.getOutputTable();
            ok = gv::MidiExporter::writeToFile (*pattern, exportBpm, it->name, target, &table);
        }
       #endif
        if (ok)
        {
            processor.getLibrary().notePlayed (itemId);
            showToast ("Saved " + target.getFileName());
        }
        else showToast ("Couldn't save " + target.getFileName());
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
    msg << "Fonts: Inter and JetBrains Mono (SIL Open Font License).\n"
           "Made with JUCE 8. SQLite (public domain).";

    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "About GrooveVault", msg, "OK", this);
}

void GrooveVaultEditor::showSettings()
{
    juce::CallOutBox::launchAsynchronously (std::make_unique<SettingsContent> (processor),
                                            settingsButton.getScreenBounds(), nullptr);
}

void GrooveVaultEditor::updateTransportButtons()
{
    const bool hostPlay = processor.getHostState().isPlaying.load();
    auto& pl = processor.getPlayer();

    playDawButton.setEnabled (processor.canControlDaw());
    playDawButton.setButtonText (hostPlay && processor.canControlDaw() ? "Stop DAW" : "Play DAW");
    playDawButton.getProperties().set ("icon", (int) (hostPlay && processor.canControlDaw() ? theme::Icon::Stop : theme::Icon::Play));
    playDawButton.setTooltip (processor.canControlDaw() ? "Starts and stops your DAW; the groove plays along in sync."
                                                        : "Pick a DAW link port first (see README), or use the DAW's own play button.");
    playDawButton.repaint();

    const bool hasItem = processor.getSelectedItem() != nullptr;
    if (hostPlay)
    {
        playButton.setEnabled (false);
        playButton.setPlaying (pl.followHost.load());
        playButton.setTooltip ("Playing along with your DAW");
    }
    else
    {
        playButton.setEnabled (hasItem);
        playButton.setPlaying (pl.auditioning.load());
        playButton.setTooltip ("Play / stop the selected groove");
    }
}

void GrooveVaultEditor::updateBottomStrip()
{
    const auto* item = processor.getSelectedItem();
    shownItemId = item != nullptr ? item->id : 0;
    shownFeel = processor.getFeel();
    preview.setPattern (processor.getLoadedPattern());
    dragTarget.setEnabledState (item != nullptr);
    exportButton.setEnabled (item != nullptr);
   #if GV_MELODIC
    dragTarget.setSubtitle ("MIDI clip");
   #else
    dragTarget.setSubtitle (dragAsAudio() ? "Audio (WAV) of the kit" : "MIDI for " + processor.getOutputMapName());
   #endif
    updateTransportButtons();
    repaint (stripArea);
}

// ------------------------------------------------------------- importing MIDI
void GrooveVaultEditor::showImportMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Your MIDI beats");
    m.addItem (1, "MIDI files...");
    m.addItem (2, "A folder of MIDI (sub-folders become styles)...");
   #if ! GV_MELODIC
    m.addSeparator();
    m.addSectionHeader ("Your samples");
    m.addItem (3, "Drum samples onto the kit...");
   #endif
    m.addSeparator();
    m.addItem (4, "Open the My MIDI folder");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&importButton), [this] (int r)
    {
        if (r == 1) chooseMidiToImport (false);
        else if (r == 2) chooseMidiToImport (true);
       #if ! GV_MELODIC
        else if (r == 3)
        {
            setTab (Tab::Kit);
            chooser = std::make_unique<juce::FileChooser> ("Choose drum samples (names like kick, snare, hat are placed for you)",
                                                           juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           gv::UserKit::audioWildcard());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const juce::FileChooser& fc)
            {
                juce::StringArray paths;
                for (auto& f : fc.getResults()) paths.add (f.getFullPathName());
                if (! paths.isEmpty() && kitPanel != nullptr) kitPanel->dropFiles (paths, -1);
            });
        }
       #endif
        else if (r == 4)
        {
            const auto dir = gv::LibraryManager::getRootDir().getChildFile ("My MIDI");
            dir.createDirectory();
            dir.startAsProcess();
        }
    });
}

void GrooveVaultEditor::chooseMidiToImport (bool folder)
{
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> (folder ? "Choose a folder of MIDI beats" : "Choose MIDI beats", start, "*.mid;*.midi");
    const int chooserFlags = juce::FileBrowserComponent::openMode
                    | (folder ? juce::FileBrowserComponent::canSelectDirectories
                              : juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems);
    chooser->launchAsync (chooserFlags, [this, folder] (const juce::FileChooser& fc)
    {
        if (folder)
        {
            const auto dir = fc.getResult();
            if (dir.isDirectory()) importMidi (gv::UserImport::findMidiFiles (dir), dir);
        }
        else if (! fc.getResults().isEmpty())
            importMidi (fc.getResults(), fc.getResults()[0].getParentDirectory());
    });
}

void GrooveVaultEditor::importMidi (const juce::Array<juce::File>& files, const juce::File& base)
{
    if (files.isEmpty()) { showToast ("No MIDI files found there."); return; }
    if (processor.getLibrary().getState() != gv::LibraryManager::State::Ready) { showToast ("The library is still loading. Try again in a moment."); return; }

   #if GV_MELODIC
    runImport (files, base, {});
   #else
    // Which drum VST were these written for? Their notes get translated to GrooveVault's own.
    juce::PopupMenu m;
    m.addSectionHeader ("These " + juce::String (files.size()) + (files.size() == 1 ? " beat was" : " beats were") + " made for...");
    const auto& maps = processor.getDrumMaps().getMaps();
    for (int i = 0; i < (int) maps.size(); ++i)
        m.addItem (1 + i, maps[(size_t) i].name, true, maps[(size_t) i].name == "General MIDI");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&importButton), [this, files, base] (int r)
    {
        const auto& ms = processor.getDrumMaps().getMaps();
        if (r <= 0 || r > (int) ms.size()) return;
        runImport (files, base, ms[(size_t) (r - 1)].name);
    });
   #endif
}

void GrooveVaultEditor::runImport (const juce::Array<juce::File>& files, const juce::File& base, const juce::String& mapName)
{
    const gv::DrumMap* map = nullptr;
   #if ! GV_MELODIC
    if (mapName.isNotEmpty() && mapName != "General MIDI") map = processor.getDrumMaps().find (mapName);
   #else
    juce::ignoreUnused (mapName);
   #endif

    const auto report = gv::UserImport::importFiles (processor.getLibrary(), files, base, map);
    showToast (report.summary());
    if (report.items == 0) return;

    // Show them: Library tab, filtered to your own MIDI.
    saveUiState();
    rebuildFilterChoices();
    restoreUiState();
    {
        const juce::ScopedValueSetter<bool> svs (restoring, true);
        search.clear(); bpmMin.clear(); bpmMax.clear();
        for (auto* c : { &styleBox, &sigBox, &kindBox, &barsBox }) c->setSelectedId (1, juce::dontSendNotification);
        for (int i = 0; i < sourceBox.getNumItems(); ++i)
            if (sourceBox.getItemText (i) == gv::UserImport::source) sourceBox.setSelectedItemIndex (i, juce::dontSendNotification);
    }
    setTab (Tab::Library);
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
    list.setVisible (showsList() && lib.getState() == gv::LibraryManager::State::Ready);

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
        || newBar != bar || std::abs (newBeat - beatInBar) > 0.05)
    {
        const bool playChanged = newPlaying != isPlaying;
        hasHost = newHasHost; isPlaying = newPlaying; isRecording = newRec;
        bpm = newBpm; sigNum = newNum; sigDen = newDen;
        bar = newBar; beatInBar = newBeat;
        repaint (chipArea);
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

    // Keep the play button honest (the processor can stop it when the DAW starts).
    const auto& pl = processor.getPlayer();
    if (! isPlaying && playButton.playing != pl.auditioning.load())
        updateTransportButtons();

    // Re-rank "For this tempo" when the tempo moves.
    if (currentTab == Tab::ForThisBpm && std::abs (rankingBpm() - lastRankBpm) > 0.5)
        rebuildView();

    const auto selId = processor.getSelectedItemId();
    if (selId != shownItemId || processor.getFeel() != shownFeel)
    {
        if (processor.getFeel() != shownFeel) showFeel();
        updateBottomStrip();
    }
    preview.setPattern (processor.getLoadedPattern());
    preview.setPlayhead (pl.loopPosition.load(), pl.isRunning.load());
    list.setPlayingId (pl.isRunning.load() ? selId : 0);

    if (toastUntil != 0 && juce::Time::getMillisecondCounter() > toastUntil)
    {
        toastUntil = 0;
        toast.clear();
        repaint();
    }
}

// --------------------------------------------------------------------- paint
void GrooveVaultEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg0);

    // Header
    g.setColour (theme::bg1);
    g.fillRect (headerArea);
    g.setColour (theme::line);
    g.fillRect (headerArea.getX(), headerArea.getBottom() - 1, headerArea.getWidth(), 1);
    theme::drawLockup (g, headerArea.withTrimmedLeft (16).withWidth (240), "GrooveVault", flavourName());

    // Transport chip
    {
        auto c = chipArea.toFloat();
        g.setColour (theme::bg2);
        g.fillRoundedRectangle (c, c.getHeight() * 0.5f);
        g.setColour (theme::line);
        g.drawRoundedRectangle (c.reduced (0.5f), c.getHeight() * 0.5f, 1.0f);
        auto in = chipArea.reduced (12, 0);
        const auto dot = ! hasHost ? theme::text3 : isRecording ? theme::rec : isPlaying ? theme::ok : theme::text3;
        g.setColour (dot);
        g.fillEllipse (in.removeFromLeft (8).toFloat().withSizeKeepingCentre (8.0f, 8.0f));
        in.removeFromLeft (8);
        g.setColour (theme::text);
        g.setFont (theme::ui (12.5f, 500));
        const juce::String state = ! hasHost ? "Standalone" : isRecording ? "Recording" : isPlaying ? "Playing" : "Stopped";
        g.drawText (state, in.removeFromLeft (isRecording ? 70 : 62), juce::Justification::centredLeft);
        g.setColour (theme::text2);
        g.setFont (theme::mono (12.0f));
        juce::String s;
        if (hasHost)
            s << bpmText (bpm) << " BPM   " << sigNum << "/" << sigDen << "   Bar " << bar << "." << juce::jlimit (1, sigNum, (int) beatInBar);
        else
            s << bpmText (processor.getPlayer().manualBpm.load()) << " BPM   audition clock";
        g.drawText (s, in, juce::Justification::centredLeft, true);
    }

    // Sidebar
    if (sideArea.getWidth() > 0)
    {
        g.setColour (theme::bg1);
        g.fillRect (sideArea);
        g.setColour (theme::line);
        g.fillRect (sideArea.getRight() - 1, sideArea.getY(), 1, sideArea.getHeight());

        auto label = [&] (juce::Component& c, const juce::String& text)
        {
            if (c.isVisible()) theme::drawSectionLabel (g, text, c.getBounds().translated (0, -18).withHeight (14).withWidth (200));
        };
        label (search, "Search");
        label (bpmMin, "Tempo range (BPM)");
        label (styleBox, "Style");
        label (sigBox, GV_MELODIC ? "Key" : "Time sig");
        label (barsBox, "Bars");
        label (kindBox, "Type");
        label (sourceBox, "Source");
        label (feelSeg, "Feel");
        if (bpmMin.isVisible())
        {
            g.setColour (theme::text3);
            g.setFont (theme::mono (12.0f));
            const auto between = juce::Rectangle<int> (bpmMin.getRight(), bpmMin.getY(), bpmMax.getX() - bpmMin.getRight(), bpmMin.getHeight());
            g.drawText ("-", between, juce::Justification::centred);
        }
        g.setColour (theme::line);
        g.fillRect (sideArea.getX() + 16, switchInstantToggle.getY() - 10, sideArea.getWidth() - 32, 1);
    }

    // Library status overlay
    auto& lib = processor.getLibrary();
    if (showsList() && lib.getState() != gv::LibraryManager::State::Ready)
    {
        g.setColour (theme::text);
        g.setFont (theme::ui (15.0f, 500));
        if (lib.getState() == gv::LibraryManager::State::Failed)
            g.drawText ("Could not open the library database.", listArea, juce::Justification::centred);
        else
        {
            g.drawText ("Setting up the groove library (first run only)  "
                            + juce::String (juce::roundToInt (lib.getProgress() * 100.0f)) + "%",
                        listArea, juce::Justification::centred);
            auto progressBar = listArea.withSizeKeepingCentre (300, 4).translated (0, 24);
            g.setColour (theme::bg3);
            g.fillRoundedRectangle (progressBar.toFloat(), 2.0f);
            g.setColour (theme::sig);
            g.fillRoundedRectangle (progressBar.withWidth ((int) (progressBar.getWidth() * lib.getProgress())).toFloat(), 2.0f);
        }
    }

    // Bottom strip
    if (stripArea.getHeight() > 0)
    {
        g.setColour (theme::bg1);
        g.fillRect (stripArea);
        g.setColour (theme::line);
        g.fillRect (stripArea.getX(), stripArea.getY(), stripArea.getWidth(), 1);

        auto info = stripInfo;
        if (const auto* item = processor.getSelectedItem())
        {
            g.setColour (theme::text);
            g.setFont (theme::ui (15.0f, 600));
            g.drawText (item->name, info.removeFromTop (info.getHeight() / 2).withTrimmedBottom (2), juce::Justification::bottomLeft, true);
            juce::String meta;
            meta << juce::roundToInt (item->bpm) << " BPM original  " << item->timeSigText() << "  "
                 << juce::roundToInt (item->bars) << (juce::roundToInt (item->bars) == 1 ? " bar" : " bars");
            if (processor.getFeel() != gv::Feel::Normal) meta << "  " << gv::feelName (processor.getFeel()).toLowerCase();
            g.setColour (theme::text2);
            g.setFont (theme::mono (11.5f));
            g.drawText (meta, info.withTrimmedTop (2), juce::Justification::topLeft, true);
        }
        else
        {
            g.setColour (theme::text3);
            g.setFont (theme::ui (13.0f));
            g.drawText ("Pick a groove. Double-click or Enter to play, drag a row onto a track.", info, juce::Justification::centredLeft, true);
        }
    }

    // Footer
    g.setColour (theme::bg1);
    g.fillRect (footerArea);
    g.setColour (theme::line);
    g.fillRect (footerArea.getX(), footerArea.getY(), footerArea.getWidth(), 1);
    g.setColour (theme::text3);
    g.setFont (theme::label());
    g.drawText ("OUTPUT", footerArea.withTrimmedLeft (16).withWidth (60), juce::Justification::centredLeft);
    g.setFont (theme::mono (11.0f));
    g.drawText ("v" JucePlugin_VersionString, footerArea.withTrimmedRight (16), juce::Justification::centredRight);
}

void GrooveVaultEditor::paintOverChildren (juce::Graphics& g)
{
    if (toast.isNotEmpty())
    {
        g.setFont (theme::ui (13.0f, 500));
        const int w = juce::jmin (getWidth() - 80, (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), toast) + 40);
        auto r = juce::Rectangle<int> (0, 0, w, 36).withCentre ({ mainArea.getCentreX(), (stripArea.getHeight() > 0 ? stripArea.getY() : footerArea.getY()) - 30 });
        g.setColour (theme::bg3);
        g.fillRoundedRectangle (r.toFloat(), theme::rPanel);
        g.setColour (theme::line2);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), theme::rPanel, 1.0f);
        g.setColour (theme::text);
        g.drawFittedText (toast, r.reduced (16, 0), juce::Justification::centred, 1);
    }

    if (fileDragActive)
    {
        g.setColour (theme::sig.withAlpha (0.08f));
        g.fillRect (getLocalBounds());
        g.setColour (theme::sig);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), theme::rPanel, 2.0f);
    }
}

void GrooveVaultEditor::resized()
{
    processor.uiState.setProperty ("w", getWidth(), nullptr);
    processor.uiState.setProperty ("h", getHeight(), nullptr);

    auto area = getLocalBounds();
    headerArea = area.removeFromTop (56);
    {
        auto h = headerArea.reduced (16, 0);
        aboutButton.setBounds (h.removeFromRight (28).withSizeKeepingCentre (28, 28));
        h.removeFromRight (4);
        settingsButton.setBounds (h.removeFromRight (28).withSizeKeepingCentre (28, 28));
        h.removeFromLeft (250);
        chipArea = h.removeFromLeft (juce::jmin (340, h.getWidth() - 20)).withSizeKeepingCentre (juce::jmin (340, h.getWidth() - 20), 30);
    }

    tabArea = area.removeFromTop (44);
    {
        auto t = tabArea.withTrimmedLeft (16).withTrimmedRight (16);
        importButton.setBounds (t.removeFromRight (96).withSizeKeepingCentre (96, theme::ctlH));
        t.removeFromRight (16);
        tabs.setBounds (t);
    }

    footerArea = area.removeFromBottom (48);
    {
        auto f = footerArea.reduced (16, 10);
        f.removeFromLeft (60);
        outputSeg.setBounds (f.removeFromLeft (270));
        f.removeFromLeft (16);
        f.removeFromRight (48);   // version
       #if ! GV_MELODIC
        mapBox.setBounds (f.removeFromLeft (juce::jmin (250, f.getWidth() / 3)));
        f.removeFromLeft (8);
       #endif
        playDawButton.setBounds (f.removeFromRight (104));
        f.removeFromRight (8);
        dawLinkBox.setBounds (f.removeFromRight (juce::jmin (240, f.getWidth())));
    }

    mainArea = area;
    layoutMain();
    if (mapEditor != nullptr) mapEditor->setBounds (getLocalBounds().reduced (40, 30));
}

void GrooveVaultEditor::layoutMain()
{
    auto area = mainArea;
    const bool list_ = showsList();
    const bool convert = currentTab == Tab::Convert;

    // Bottom strip: the player (hidden on the converter page, which has its own drag and save)
    stripArea = convert ? juce::Rectangle<int>() : area.removeFromBottom (84);
    for (juce::Component* c : { (juce::Component*) &playButton, (juce::Component*) &preview, (juce::Component*) &dragTarget,
                                (juce::Component*) &exportButton })
        c->setVisible (! convert);
    dragKind.setVisible (! convert && ! GV_MELODIC);
    if (! convert)
    {
        auto s = stripArea.withTrimmedTop (1).reduced (16, 12);
        playButton.setBounds (s.removeFromLeft (52).withSizeKeepingCentre (52, 52));
        s.removeFromLeft (14);
        stripInfo = s.removeFromLeft (juce::jmin (260, s.getWidth() / 4));
        s.removeFromLeft (16);
        auto right = s.removeFromRight (GV_MELODIC ? 270 : 300);
        {
            auto r = right;
            auto side = r.removeFromRight (GV_MELODIC ? 80 : 110);
           #if ! GV_MELODIC
            dragKind.setBounds (side.removeFromTop (26).withTrimmedLeft (10));
            side.removeFromTop (8);
            exportButton.setBounds (side.removeFromTop (26).withTrimmedLeft (10));
           #else
            exportButton.setBounds (side.withSizeKeepingCentre (side.getWidth() - 10, 28).withTrimmedLeft (0).translated (5, 0));
           #endif
            dragTarget.setBounds (r);
        }
        s.removeFromRight (16);
        preview.setBounds (s);
    }

    // Sidebar
    const bool side = list_;
    sideArea = side ? area.removeFromLeft (232) : juce::Rectangle<int>();
    for (juce::Component* c : { (juce::Component*) &search, (juce::Component*) &bpmMin, (juce::Component*) &bpmMax,
                                (juce::Component*) &bpmHalfDouble, (juce::Component*) &styleBox, (juce::Component*) &sigBox,
                                (juce::Component*) &kindBox, (juce::Component*) &barsBox, (juce::Component*) &sourceBox,
                                (juce::Component*) &feelSeg, (juce::Component*) &followHostToggle,
                                (juce::Component*) &switchInstantToggle, (juce::Component*) &clearFilters })
        c->setVisible (side);
    if (side)
    {
        auto s = sideArea.withTrimmedRight (1).reduced (16, 12);
        const int lab = 18, gap = 10, h = theme::ctlH;
        auto bottom = s.removeFromBottom (52);
        switchInstantToggle.setBounds (bottom.removeFromBottom (24));
        bottom.removeFromBottom (4);
        followHostToggle.setBounds (bottom.removeFromBottom (24));

        auto row = [&] () { s.removeFromTop (lab); auto r = s.removeFromTop (h); s.removeFromTop (gap); return r; };
        {
            auto r = row();
            search.setBounds (r);
            clearFilters.setBounds (r.withY (r.getY() - lab - 6).withHeight (22).removeFromRight (52));
        }
        {
            auto r = row();
            bpmHalfDouble.setBounds (r.removeFromRight (60));
            r.removeFromRight (8);
            const int w = (r.getWidth() - 18) / 2;
            bpmMin.setBounds (r.removeFromLeft (w));
            bpmMax.setBounds (r.removeFromRight (w));
        }
        styleBox.setBounds (row());
        {
            auto r = row();
            const int w = (r.getWidth() - 8) / 2;
            sigBox.setBounds (r.removeFromLeft (w));
            barsBox.setBounds (r.removeFromRight (w));
        }
        {
            auto r = row();
            const int w = (r.getWidth() - 8) / 2;
            kindBox.setBounds (r.removeFromLeft (w));
            sourceBox.setBounds (r.removeFromRight (w));
        }
        feelSeg.setBounds (row());
    }

    area = area.reduced (convert || currentTab == Tab::Kit ? 16 : 0, 0);
    listArea = area;
    if (searchPanel != nullptr)
    {
        searchPanel->setVisible (currentTab == Tab::Search);
        if (currentTab == Tab::Search)
        {
            auto sp = listArea.reduced (12, 0).withTrimmedTop (10);
            const int h = juce::jlimit (190, gv::SearchPanel::preferredHeight, (int) (sp.getHeight() * 0.48));
            searchPanel->setBounds (sp.removeFromTop (h));
            listArea = listArea.withTop (searchPanel->getBottom() + 8);
        }
    }
    list.setBounds (listArea.withTrimmedLeft (4));
    list.setVisible (list_ && processor.getLibrary().getState() == gv::LibraryManager::State::Ready);

    if (convertPanel != nullptr)
    {
        convertPanel->setVisible (convert);
        convertPanel->setBounds (area.withTrimmedTop (12).withTrimmedBottom (12));
    }
    if (kitPanel != nullptr)
    {
        kitPanel->setVisible (currentTab == Tab::Kit);
        kitPanel->setBounds (area.withTrimmedTop (14).withTrimmedBottom (10));
    }
}

void GrooveVaultEditor::rebuildDawLinkChoices()
{
    dawLinkBox.clear (juce::dontSendNotification);
    dawLinkBox.addItem ("Off", 1);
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
    mapBox.addSeparator();
    mapBox.addItem ("Manage maps...", manageMapsId);
    mapBox.setText (processor.getOutputMapName(), juce::dontSendNotification);
    updateBottomStrip();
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

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mapBox), [this, current, builtIn] (int r)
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
        convertPanel->setStatus ("Imported map \"" + name + "\". " + message + " Use Manage maps > Edit to check it.");
    }
    if (message.isNotEmpty() && currentTab != Tab::Convert)
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Map imported: " + name,
                                                message + "\nUse Manage maps > Edit to check or finish it.", "OK", this);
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
bool GrooveVaultEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey)
    {
        if (auto* item = processor.getSelectedItem()) playFromUi (*item);
        return true;
    }
    return false;
}

bool GrooveVaultEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
    {
        const juce::File file (f);
        if (file.isDirectory() || file.hasFileExtension ("mid;midi"))
            return true;
       #if ! GV_MELODIC
        if (file.hasFileExtension ("gvmap;drm;txt;csv") || gv::UserKit::isAudioFile (file))
            return true;
       #endif
    }
    return false;
}

void GrooveVaultEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragActive = false;
    repaint();

    juce::Array<juce::File> midi;
    juce::StringArray audio;
    juce::File folder;
    for (auto& f : files)
    {
        const juce::File file (f);
        if (file.isDirectory())                    folder = file;
        else if (file.hasFileExtension ("mid;midi")) midi.add (file);
       #if ! GV_MELODIC
        else if (gv::UserKit::isAudioFile (file))  audio.add (f);
        else if (file.hasFileExtension ("gvmap;drm;txt;csv")) { importMapFile (file); return; }
       #endif
    }

    if (folder != juce::File())
    {
        auto found = gv::UserImport::findMidiFiles (folder);
        if (! found.isEmpty()) { importMidi (found, folder); return; }
       #if ! GV_MELODIC
        setTab (Tab::Kit);
        if (kitPanel != nullptr) kitPanel->dropFiles (files, -1);
       #endif
        return;
    }

   #if ! GV_MELODIC
    if (! audio.isEmpty())
    {
        setTab (Tab::Kit);
        if (kitPanel != nullptr) kitPanel->dropFiles (audio, -1);
        return;
    }
    if (midi.size() == 1 && currentTab == Tab::Search && searchPanel != nullptr)
    {
        searchPanel->loadClip (midi[0]);
        return;
    }
    if (midi.size() == 1 && currentTab == Tab::Convert && convertPanel != nullptr)
    {
        convertPanel->loadClip (midi[0]);
        return;
    }
   #endif
    if (! midi.isEmpty())
        importMidi (midi, midi[0].getParentDirectory());
}
