#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "ui/GrooveList.h"
#include "ui/Theme.h"
#include "ui/DragButton.h"
#include "ui/ConvertPanel.h"
#include "ui/MapEditor.h"
#include "ui/SearchPanel.h"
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
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    enum class Tab { ForThisBpm, Library, Favourites, Convert, Search };


    void timerCallback() override;
    void libraryLoaded();
    void rebuildFilterChoices();
    void rebuildView();
    void saveUiState();
    void restoreUiState();
    void setTab (Tab t);

    void selectFromUi (const gv::LibraryItem& item);
    void playFromUi (const gv::LibraryItem& item);
    void toggleFavourite (const gv::LibraryItem& item);
    void dragOut (const gv::LibraryItem& item, juce::Component* source);
    void exportSelected();
    juce::File renderToTemp (const gv::LibraryItem& item);
    void showAbout();
    void updateTransportButtons();

    double rankingBpm() const;

    // drum maps + converter (Drums plugin)
    void rebuildMapChoices();
    void showMapsMenu();
    void importMapFile (const juce::File& f);
    void openMapEditor (const gv::DrumMap& start, bool isNew);
    void closeMapEditor();
    void dragConverted (juce::Component* source);
    void exportConverted();
    void layoutMain();

    GrooveVaultProcessor& processor;
    gv::theme::LookAndFeel lnf;

    // Header
    juce::TextButton auditionButton, aboutButton { "About" };
    juce::ToggleButton followHostToggle { "Play with DAW" }, switchInstantToggle { "Switch instantly" };

    // Tabs
    juce::TextButton tabForBpm { "For this BPM" }, tabLibrary { "Library" }, tabFavourites { "Favourites" },
                     tabMostPlayed { "Most Played" }, tabHistory { "History" }, tabConverted { "Converted" },
                     tabConvert { "Convert MIDI" }, tabSearch { "Find by pattern" };
    Tab currentTab = Tab::ForThisBpm;

    // Filters
    juce::TextEditor search;
    juce::ComboBox styleBox, sigBox, kindBox, barsBox, sourceBox;

    gv::GrooveList list;

    // Footer
    juce::ToggleButton outBuiltIn, outMidi { "MIDI Out" }, outBoth { "Both" };
    juce::ToggleButton useHostTempoToggle { "Use host BPM" };
    juce::Slider manualBpm;
    juce::TextButton exportButton { "Export..." };
    juce::Label mapLabel { {}, "Drum map" };
    juce::ComboBox mapBox;
    juce::TextButton mapsButton { "Maps..." };
    juce::ComboBox feelBox;
    void showFeel();
    juce::Label dawLinkLabel { {}, "Control DAW play" };
    juce::ComboBox dawLinkBox;
    void rebuildDawLinkChoices();
    std::unique_ptr<gv::ConvertPanel> convertPanel;
    std::unique_ptr<gv::MapEditor> mapEditor;
    std::unique_ptr<gv::SearchPanel> searchPanel;
    std::vector<gv::LibraryItem> searchShown;            // result rows (copies with the match in the name)
    std::map<juce::int64, gv::Feel> searchFeel;          // item id -> feel it matched at
    int seenSearchGeneration = -1;
    void runSearch (const std::vector<const gv::LibraryItem*>& filtered);
    std::unique_ptr<gv::DragButton> dragButton;
    std::unique_ptr<juce::FileChooser> chooser;

    // Cached transport for repaint-on-change
    bool   hasHost = false, isPlaying = false, isRecording = false;
    double bpm = 120.0, lastRankBpm = -1.0;
    int    sigNum = 4, sigDen = 4, bar = 1;
    double beatInBar = 1.0, loopPos = 0.0;
    int    seenLibraryGeneration = -1;
    bool   restoring = false;
    bool   dawControlShown = false;

    juce::Rectangle<int> headerArea, sideArea, filterArea, listArea, infoArea, footerArea, mainArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrooveVaultEditor)
};
