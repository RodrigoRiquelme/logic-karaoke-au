cmake_minimum_required(VERSION 3.22)
project(LogicKaraoke VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

# ---------------------------------------------------------------------------
# Pure C++ core (no JUCE) - parser, timing model, tap-sync. Unit-testable.
# ---------------------------------------------------------------------------
add_library(karaoke_core STATIC
    Source/LrcParser.cpp
    Source/LyricsModel.cpp
    Source/TapSyncRecorder.cpp
    Source/RemoteJson.cpp
    Source/Playlist.cpp
    Source/QrCode.cpp)
target_include_directories(karaoke_core PUBLIC Source)
set_target_properties(karaoke_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

enable_testing()
add_executable(karaoke_tests Tests/tests.cpp)
target_link_libraries(karaoke_tests PRIVATE karaoke_core)
add_test(NAME karaoke_tests COMMAND karaoke_tests)

# ---------------------------------------------------------------------------
# Audio Unit plugin (MIDI FX) built with JUCE
# ---------------------------------------------------------------------------
option(KARAOKE_BUILD_PLUGIN "Build the AU plugin (downloads JUCE)" ON)
option(KARAOKE_COPY_PLUGIN "Copy the built plugin to ~/Library/Audio/Plug-Ins" ON)

if(KARAOKE_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(KaraokeLyrics
        COMPANY_NAME "Gamelena"
        BUNDLE_ID com.gamelena.karaokelyrics
        PRODUCT_NAME "Karaoke Lyrics"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT TRUE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD ${KARAOKE_COPY_PLUGIN}
        PLUGIN_MANUFACTURER_CODE Gmln
        PLUGIN_CODE Krok
        FORMATS AU VST3)

    target_sources(KaraokeLyrics PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/LyricsView.cpp
        Source/RemoteServer.cpp)

    target_compile_definitions(KaraokeLyrics PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(KaraokeLyrics
        PRIVATE
            karaoke_core
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Smoke test: real sockets against RemoteServer
    juce_add_console_app(remote_server_tests PRODUCT_NAME "remote_server_tests")
    target_sources(remote_server_tests PRIVATE Tests/remote_server_tests.cpp Source/RemoteServer.cpp)
    target_include_directories(remote_server_tests PRIVATE Source)
    target_compile_definitions(remote_server_tests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_link_libraries(remote_server_tests PRIVATE juce::juce_core karaoke_core
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME remote_server_tests COMMAND remote_server_tests)
endif()
