cmake_minimum_required(VERSION 3.22)
project(CyberRoomPro VERSION 2.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ------------------------------------------------------------------------------
# Target 1: Cyber Room Pro VST3 Plugin (REAPER x64)
# ------------------------------------------------------------------------------
juce_add_plugin(CyberRoomPro
    COMPANY_NAME "CyberAudio"
    PLUGIN_MANUFACTURER_CODE Cybr
    PLUGIN_CODE Crp2
    FORMATS VST3 Standalone
    PRODUCT_NAME "Cyber Room Pro"
    COPY_PLUGIN_AFTER_BUILD FALSE
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
)

juce_generate_juce_header(CyberRoomPro)

target_sources(CyberRoomPro
    PRIVATE
        Source/Plugin/PluginProcessor.cpp
        Source/Plugin/PluginProcessor.h
        Source/Plugin/PluginEditor.cpp
        Source/Plugin/PluginEditor.h
        Source/Shared/CalibrationProfile.h
        Source/Shared/CyberLookAndFeel.h
)

target_compile_definitions(CyberRoomPro
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_MODAL_LOOPS_PERMITTED=0
)

target_link_libraries(CyberRoomPro
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ------------------------------------------------------------------------------
# Target 2: Cyber Room Pro Measure Standalone (Windows ASIO + WASAPI + DirectSound)
# ------------------------------------------------------------------------------
juce_add_gui_app(CyberRoomProMeasure
    COMPANY_NAME "CyberAudio"
    PRODUCT_NAME "Cyber Room Pro Measure"
)

juce_generate_juce_header(CyberRoomProMeasure)

target_sources(CyberRoomProMeasure
    PRIVATE
        Source/Measure/Main.cpp
        Source/Shared/CalibrationProfile.h
        Source/Shared/CyberLookAndFeel.h
)

target_include_directories(CyberRoomProMeasure
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/asiosdk
)

target_compile_definitions(CyberRoomProMeasure
    PRIVATE
        JUCE_ASIO=1
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0
)

target_link_libraries(CyberRoomProMeasure
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
