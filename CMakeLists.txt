cmake_minimum_required(VERSION 3.22)

project(GrooveVault VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(GV_BUILD_TESTS "Build the GrooveVault unit tests" ON)

# --- JUCE ------------------------------------------------------------------
# If libs/JUCE exists (git submodule or a manual copy) we use it.
# Otherwise CMake downloads JUCE 8 automatically the first time you configure.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/JUCE/CMakeLists.txt")
    add_subdirectory(libs/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.10
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# --- SQLite (vendored amalgamation, public domain) --------------------------
add_library(gv_sqlite STATIC libs/sqlite/sqlite3.c)
target_include_directories(gv_sqlite PUBLIC libs/sqlite)
target_compile_definitions(gv_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION=1 SQLITE_DQS=0)
set_target_properties(gv_sqlite PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --- Shared sources ----------------------------------------------------------
set(GV_ENGINE_SOURCES
    src/engine/Pattern.cpp
    src/engine/DrumMap.cpp
    src/engine/GroovePlayer.cpp
    src/engine/KitSampler.cpp
    src/engine/PolySynth.cpp
    src/engine/ClipConverter.cpp
    src/library/Recommender.cpp
    src/library/GrooveSearch.cpp
    src/library/Importer.cpp
    src/library/LibraryDB.cpp
    src/export/MidiExporter.cpp)

set(GV_PLUGIN_SOURCES
    ${GV_ENGINE_SOURCES}
    src/library/LibraryManager.cpp
    src/library/DrumMapLibrary.cpp
    src/library/UserImport.cpp
    src/engine/UserKit.cpp
    src/export/AudioExporter.cpp
    src/ui/Theme.cpp
    src/ui/KitPanel.cpp
    src/ui/GrooveList.cpp
    src/ui/ConvertPanel.cpp
    src/ui/MapEditor.cpp
    src/ui/SearchPanel.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

# --- Bundled content ---------------------------------------------------------
juce_add_binary_data(GVDrumsData   HEADER_NAME GVData.h NAMESPACE GVData
                     SOURCES resources/drums/groove-v1.0.0-midionly.zip)
juce_add_binary_data(GVMelodicData HEADER_NAME GVData.h NAMESPACE GVData
                     SOURCES resources/melodic/melodic_pack.zip)
juce_add_binary_data(GVFonts HEADER_NAME GVFonts.h NAMESPACE GVFonts
                     SOURCES resources/fonts/Inter-Regular.ttf
                             resources/fonts/Inter-Medium.ttf
                             resources/fonts/Inter-SemiBold.ttf
                             resources/fonts/JetBrainsMono-Regular.ttf
                             resources/fonts/JetBrainsMono-Medium.ttf)

# --- One plugin per flavour ---------------------------------------------------
function(gv_add_flavour target product code melodic data)
    juce_add_plugin(${target}
        COMPANY_NAME                "Red Media"
        COMPANY_WEBSITE             ""
        BUNDLE_ID                   "com.redmedia.${target}"
        PLUGIN_MANUFACTURER_CODE    RdMd
        PLUGIN_CODE                 ${code}
        FORMATS                     VST3 Standalone
        PRODUCT_NAME                "${product}"
        IS_SYNTH                    TRUE
        NEEDS_MIDI_INPUT            TRUE
        NEEDS_MIDI_OUTPUT           TRUE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        VST3_CATEGORIES             Instrument ${ARGN}
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    target_sources(${target} PRIVATE ${GV_PLUGIN_SOURCES})

    target_compile_definitions(${target} PUBLIC
        GV_MELODIC=${melodic}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_USE_MP3AUDIOFORMAT=1)

    target_link_libraries(${target}
        PRIVATE
            ${data}
            GVFonts
            gv_sqlite
            juce::juce_audio_utils
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

gv_add_flavour(GrooveVaultDrums   "GrooveVault Drums"   GvDr 0 GVDrumsData   Drum)
gv_add_flavour(GrooveVaultMelodic "GrooveVault Melodic" GvMl 1 GVMelodicData Synth)

# --- Tests ----------------------------------------------------------------------
if (GV_BUILD_TESTS)
    juce_add_console_app(GrooveVaultTests PRODUCT_NAME "GrooveVaultTests")
    target_sources(GrooveVaultTests PRIVATE tests/TestMain.cpp ${GV_ENGINE_SOURCES})
    target_compile_definitions(GrooveVaultTests PRIVATE
        JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0
        GV_TEST_GMD_ZIP="${CMAKE_CURRENT_SOURCE_DIR}/resources/drums/groove-v1.0.0-midionly.zip"
        GV_TEST_MELODIC_ZIP="${CMAKE_CURRENT_SOURCE_DIR}/resources/melodic/melodic_pack.zip")
    target_link_libraries(GrooveVaultTests PRIVATE
        gv_sqlite juce::juce_core juce::juce_audio_basics juce::juce_events
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
