# GrooveVault Harmony: chord-aware helper (analyzer) + Harmony Link (per-track sender).
# Built from the top-level CMakeLists, which provides JUCE.

set(HM_THEORY_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/theory/Theory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/theory/Feels.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/theory/Voicer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/theory/Patterns.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/theory/ChordTracker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/theory/Guide.cpp)

set(HM_CORE_SOURCES
    ${HM_THEORY_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/bus/HarmonyBus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ClipWriter.cpp)

function(hm_add_plugin target product code link)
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
        VST3_CATEGORIES             Instrument Tools
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    target_sources(${target} PRIVATE
        ${HM_CORE_SOURCES}
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/engine/PolySynth.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/HarmonyProcessor.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/HarmonyEditor.cpp)

    target_compile_definitions(${target} PUBLIC
        HM_LINK=${link}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

hm_add_plugin(GrooveVaultHarmony     "GrooveVault Harmony"      GvHm 0)
hm_add_plugin(GrooveVaultHarmonyLink "GrooveVault Harmony Link" GvHl 1)

if (GV_BUILD_TESTS)
    juce_add_console_app(HarmonyTests PRODUCT_NAME "HarmonyTests")
    target_sources(HarmonyTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests/HarmonyTests.cpp ${HM_CORE_SOURCES})
    target_compile_definitions(HarmonyTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_link_libraries(HarmonyTests PRIVATE
        juce::juce_core juce::juce_audio_basics juce::juce_events
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
