#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "ui/GrooveList.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"
#include "ui/ConvertPanel.h"
#include "ui/MapEditor.h"
#include "ui/SearchPanel.h"
#include "ui/KitPanel.h"
#include <map>

class GrooveVaultEditor final : public juce::AudioProcessorEditor,
                                public juce::DragAndDropContainer,
                                public juce::FileDragAndDropTarget,
                                private juce::Timer
{
public:
    explicit GrooveVaultEditor (GrooveVaultProcessor&);
    ~GrooveVaultEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileDragActive = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { fileDragActive = false; repaint(); }

private:
    // Stored in the plugin state, so keep the numbers.
    enum class Tab { ForThisBpm = 0, Library = 1, Favourites = 2, Convert = 3, Search = 4, Kit = 5, MostPlayed = 6, History = 7 };

    void timerCallback() override;
    void libraryLoaded();
    void rebuildFilterChoices();
    void rebuildView();
    void updateTabCounts();
    void saveUiState();
    void restoreUiState();
    void setTab (Tab t);
    bool showsList() const { return currentTab != Tab::Convert && currentTab != Tab::Kit; }

    void selectFromUi (const gv::LibraryItem& item);
    void playFromUi (const gv::LibraryItem& item);
    void toggleFavourite (const gv::LibraryItem& item);
    void dragOut (const gv::LibraryItem& item, juce::Component* source);
    void exportSelected();
    juce::File renderToTemp (const gv::LibraryItem& item, bool audio);
    void showAbout();
    void showSettings();
    void updateTransportButtons();
    void updateBottomStrip();
    bool dragAsAudio() const;

    double rankingBpm() const;
    bool passesBpmRange (double itemBpm) const;

    // importing your own MIDI
    void showImportMenu();
    void chooseMidiToImport (bool folder);
    void importMidi (const juce::Array<juce::File>& files, const juce::File& base);
    void runImport (const juce::Array<juce::File>& files, const juce::File& base, const juce::String& mapName);

    // drum maps + converter (Drums plugin)
    void rebuildMapChoices();
    void showMapsMenu();
    void importMapFile (const juce::File& f);
    void openMapEditor (const gv::DrumMap& start, bool isNew);
    void closeMapEditor();
    void dragConverted (juce::Component* source);
    void exportConverted();
    void layoutMain();
    void rebuildDawLinkChoices();
    void showFeel();
    void runSearch (const std::vector<const gv::LibraryItem*>& filtered);

    GrooveVaultProcessor& processor;
    gv::theme::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    // Header
    juce::TextButton settingsButton, aboutButton;

    // Tabs
    gv::TabBar tabs;
    juce::TextButton importButton { "Import" };
    Tab currentTab = Tab::ForThisBpm;

    // Sidebar filters
    juce::TextEditor search;
    juce::TextEditor bpmMin, bpmMax;
    juce::TextButton bpmHalfDouble { "x2" };
    juce::ComboBox styleBox, sigBox, kindBox, barsBox, sourceBox;
    gv::Segmented feelSeg { { "Normal", "Half", "Double" } };
    juce::ToggleButton followHostToggle { "Follow host" }, switchInstantToggle { "Switch instantly" };
    juce::TextButton clearFilters { "Clear" };

    gv::GrooveList list;

    // Bottom strip
    gv::PlayButton playButton;
    gv::StepPreview preview;
    gv::DragTarget dragTarget;
    gv::Segmented dragKind { { "MIDI", "Audio" } };
    juce::TextButton exportButton;

    // Footer
    gv::Segmented outputSeg;
    juce::ComboBox mapBox;
    juce::ComboBox dawLinkBox;
    juce::TextButton playDawButton { "Play DAW" };

    std::unique_ptr<gv::ConvertPanel> convertPanel;
    std::unique_ptr<gv::MapEditor> mapEditor;
    std::unique_ptr<gv::SearchPanel> searchPanel;
    std::unique_ptr<gv::KitPanel> kitPanel;
    std::vector<gv::LibraryItem> searchShown;            // result rows (copies)
    std::map<juce::int64, std::pair<float, gv::Feel>> searchMatch;   // item id -> score, feel it matched at
    int seenSearchGeneration = -1;
    std::unique_ptr<juce::FileChooser> chooser;

    // Cached transport for repaint-on-change
    bool   hasHost = false, isPlaying = false, isRecording = false;
    double bpm = 120.0, lastRankBpm = -1.0;
    int    sigNum = 4, sigDen = 4, bar = 1;
    double beatInBar = 1.0;
    int    seenLibraryGeneration = -1;
    bool   restoring = false, fileDragActive = false;
    bool   dawControlShown = false;
    juce::int64 shownItemId = -1;
    gv::Feel shownFeel = gv::Feel::Normal;
    juce::String toast;
    juce::uint32 toastUntil = 0;
    void showToast (const juce::String& s) { toast = s; toastUntil = juce::Time::getMillisecondCounter() + 6000; repaint(); }

    juce::Rectangle<int> headerArea, chipArea, tabArea, sideArea, mainArea, listArea, stripArea, stripInfo, footerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrooveVaultEditor)
};
