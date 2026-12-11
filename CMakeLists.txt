cmake_minimum_required(VERSION 3.22)
project(ChordAdicto VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# En macOS: binario universal (Apple Silicon + Intel)
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

# JUCE: carpeta ./JUCE (git clone --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE)
add_subdirectory(JUCE)

option(CHORDADICTO_COPY_AFTER_BUILD "Copiar el plugin a la carpeta de plugins del sistema" ON)
option(CHORDADICTO_TESTS "Compilar los tests" OFF)

set(CHORDADICTO_FORMATS VST3)
if(APPLE)
    list(APPEND CHORDADICTO_FORMATS AU)
endif()

juce_add_plugin(ChordAdicto
    COMPANY_NAME            "0600musica"
    BUNDLE_ID               "com.0600musica.chordadicto"
    PLUGIN_MANUFACTURER_CODE O6mu
    PLUGIN_CODE             Chad
    PLUGIN_NAME             "Chord Adicto"
    PRODUCT_NAME            "ChordAdicto"
    FORMATS                 ${CHORDADICTO_FORMATS}

    # Efecto MIDI puro (en Logic aparece en "MIDI FX")
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       TRUE
    IS_MIDI_EFFECT          TRUE
    AU_MAIN_TYPE            kAudioUnitType_MIDIProcessor
    VST3_CATEGORIES         Fx

    COPY_PLUGIN_AFTER_BUILD ${CHORDADICTO_COPY_AFTER_BUILD}
)

target_sources(ChordAdicto PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

# letra: JetBrains Mono (licencia OFL), la misma de Node
juce_add_binary_data(ChordAdictoFonts SOURCES
    Resources/Fonts/JetBrainsMonoNL-Light.ttf
    Resources/Fonts/JetBrainsMonoNL-Regular.ttf
    Resources/Fonts/JetBrainsMonoNL-Medium.ttf
    Resources/Fonts/JetBrainsMonoNL-SemiBold.ttf)

target_compile_definitions(ChordAdicto PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ChordAdicto
    PRIVATE
        juce::juce_audio_utils
        ChordAdictoFonts
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(CHORDADICTO_TESTS)
    add_executable(EngineTest Tests/EngineTest.cpp)
    target_include_directories(EngineTest PRIVATE Source)

    juce_add_console_app(ProcessorTest)
    target_sources(ProcessorTest PRIVATE
        Tests/ProcessorTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_compile_definitions(ProcessorTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(ProcessorTest PRIVATE
        juce::juce_audio_utils
        ChordAdictoFonts
        juce::juce_recommended_config_flags)
endif()
