#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "VocalChain.h"

namespace ParamIDs
{
    inline constexpr const char* input    = "input";
    inline constexpr const char* magic    = "magic";
    inline constexpr const char* tune     = "tune";
    inline constexpr const char* tuneKey  = "tuneKey";
    inline constexpr const char* clean    = "clean";
    inline constexpr const char* deess    = "deess";
    inline constexpr const char* clarity  = "clarity";
    inline constexpr const char* warmth   = "warmth";
    inline constexpr const char* presence = "presence";
    inline constexpr const char* air      = "air";
    inline constexpr const char* comp     = "comp";
    inline constexpr const char* density  = "density";
    inline constexpr const char* reverb   = "reverb";
    inline constexpr const char* delay    = "delay";
    inline constexpr const char* delayDiv = "delayDiv";
    inline constexpr const char* output   = "output";
    inline constexpr const char* mix      = "mix";
    inline constexpr const char* bypass   = "bypass";
}

// Nomes das opções de tom da afinação ("Cromático", "C maior", "C menor", ...)
juce::StringArray tuneKeyNames();

class AuraVocalProcessor : public juce::AudioProcessor
{
public:
    AuraVocalProcessor();
    ~AuraVocalProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    VocalChain chain;

    // ---- IA MIX: captura da voz que entra no plugin ----
    static constexpr double captureSeconds = 12.0;
    void startCapture();
    void stopCapture()                      { capturing.store (false); }
    bool isCapturing() const                { return capturing.load(); }
    float captureProgress() const;          // 0..1
    float captureInputLevel() const         { return captureLevel.load(); }
    std::vector<float> takeCapture (double& sampleRateOut);
    void applyMix (const ChainSettings& s); // aplica todos os knobs escolhidos pela IA
    void applyValues (const std::vector<std::pair<juce::String, float>>& values); // aplica só os knobs indicados

    // ---- efeitos por trecho (tempos em segundos na linha do tempo da DAW) ----
    std::vector<Region> getRegions() const;
    void setRegions (const std::vector<Region>& r);   // thread da interface
    double hostTimeSeconds() const  { return lastHostTime.load(); }
    bool hostIsPlaying() const      { return lastHostPlaying.load(); }

private:
    float get (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    int currentPreset = 0;
    double lastBpm = 120.0;

    std::vector<float> captureBuffer;
    std::atomic<int> captureWrite { 0 };
    std::atomic<bool> capturing { false };
    std::atomic<float> captureLevel { 0.0f };
    double currentSampleRate = 44100.0;

    std::vector<Region> regionsUi;         // cópia da interface
    RegionList regionsShared;              // cópia lida pelo áudio (protegida por regionLock)
    juce::SpinLock regionLock;
    std::atomic<double> lastHostTime { 0.0 };
    std::atomic<bool> lastHostPlaying { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AuraVocalProcessor)
};
