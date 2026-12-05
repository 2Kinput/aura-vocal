cmake_minimum_required(VERSION 3.22)
project(AuraVocal VERSION 1.2.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Runtime do Visual C++ embutido: o plugin roda em qualquer PC sem instalar o VC++ Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Caminho do JUCE (baixado em ../.tools/JUCE). Pode ser trocado com -DJUCE_DIR=...
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.tools/JUCE" CACHE PATH "Pasta do JUCE")
add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)

juce_add_plugin(AuraVocal
    COMPANY_NAME                "Aura Audio"
    BUNDLE_ID                   com.auraaudio.auravocal
    ICON_BIG                    "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    PLUGIN_MANUFACTURER_CODE    Aura
    PLUGIN_CODE                 AVcp
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "AURA Vocal"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Dynamics EQ
    AU_MAIN_TYPE                kAudioUnitType_Effect)

target_sources(AuraVocal PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/VocalChain.cpp)

target_compile_definitions(AuraVocal PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

if (MSVC)
    target_compile_options(AuraVocal PRIVATE /utf-8)
endif()

# Teste da DSP (console)
juce_add_console_app(AuraDspTest PRODUCT_NAME "AuraDspTest")
target_sources(AuraDspTest PRIVATE Tests/DspTest.cpp Source/VocalChain.cpp)
target_compile_definitions(AuraDspTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
if (MSVC)
    target_compile_options(AuraDspTest PRIVATE /utf-8)
endif()
target_link_libraries(AuraDspTest PRIVATE juce::juce_audio_basics juce::juce_recommended_config_flags)

# Análise antes/depois e calibração
foreach (tool LiftAnalyze LiftMatch LiftDeep AssistTest)
    juce_add_console_app(${tool} PRODUCT_NAME "${tool}")
    target_compile_definitions(${tool} PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    if (MSVC)
        target_compile_options(${tool} PRIVATE /utf-8)
    endif()
    target_link_libraries(${tool} PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)
endforeach()
target_sources(LiftAnalyze PRIVATE Tests/LiftAnalyze.cpp)
target_sources(LiftDeep PRIVATE Tests/LiftDeep.cpp)
target_sources(AssistTest PRIVATE Tests/AssistTest.cpp)

# Mini-host: processa arquivos pelo VST3 instalado
juce_add_console_app(HostRender PRODUCT_NAME "HostRender")
target_sources(HostRender PRIVATE Tests/HostRender.cpp)
target_compile_definitions(HostRender PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_PLUGINHOST_VST3=1)
if (MSVC)
    target_compile_options(HostRender PRIVATE /utf-8)
endif()
target_link_libraries(HostRender PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)
target_sources(LiftMatch PRIVATE Tests/LiftMatch.cpp Source/VocalChain.cpp)

# Teste dos comandos de texto e efeitos por trecho
juce_add_console_app(CommandTest PRODUCT_NAME "CommandTest")
target_sources(CommandTest PRIVATE Tests/CommandTest.cpp Source/VocalChain.cpp)
target_compile_definitions(CommandTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
if (MSVC)
    target_compile_options(CommandTest PRIVATE /utf-8)
endif()
target_link_libraries(CommandTest PRIVATE juce::juce_audio_basics juce::juce_recommended_config_flags)

# Gerador de ícones (Resources/icon.png, icon.ico e web/icon-*.png)
juce_add_console_app(AuraIconGen PRODUCT_NAME "AuraIconGen")
target_sources(AuraIconGen PRIVATE Tests/IconGen.cpp)
target_compile_definitions(AuraIconGen PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
if (MSVC)
    target_compile_options(AuraIconGen PRIVATE /utf-8)
endif()
target_link_libraries(AuraIconGen PRIVATE juce::juce_gui_basics juce::juce_recommended_config_flags)

# Captura da interface em PNG
juce_add_console_app(AuraSnapshot PRODUCT_NAME "AuraSnapshot")
target_sources(AuraSnapshot PRIVATE Tests/Snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/VocalChain.cpp)
target_compile_definitions(AuraSnapshot PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0
    JucePlugin_Name="AURA Vocal" JUCE_STANDALONE_APPLICATION=1)
if (MSVC)
    target_compile_options(AuraSnapshot PRIVATE /utf-8)
endif()
target_link_libraries(AuraSnapshot PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

target_link_libraries(AuraVocal
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
