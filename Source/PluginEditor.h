#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "AuraLookAndFeel.h"
#include "AiMixPanel.h"
#include "TextFxPanel.h"

// Knob com nome e valor
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const char* paramId, const juce::String& name,
          const juce::String& tooltip, bool isMagic = false);

    void resized() override;
    juce::Slider slider;

private:
    juce::Label nameLabel, valueLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    bool magic;
};

// VU analógico que mostra a redução de ganho
class VuMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setValue (float grDb);
    void paint (juce::Graphics&) override;

private:
    float value = 0.0f;
    static float toPos (float db) { return std::sqrt (juce::jlimit (0.0f, 20.0f, db) / 20.0f); }
};

// Medidor vertical em LEDs
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (juce::String n) : name (std::move (n)) {}
    void setLevel (float linear);
    void paint (juce::Graphics&) override;

private:
    juce::String name;
    float level = 0.0f, peakHold = 0.0f;
    int holdFrames = 0;
};

class AuraVocalEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AuraVocalEditor (AuraVocalProcessor&);
    ~AuraVocalEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPresetBox();
    void drawSection (juce::Graphics&, juce::Rectangle<int>, const juce::String& title);

    AuraVocalProcessor& proc;
    AuraLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    Knob magic, input, output, tune, clean, deess, clarity, warmth, presence, air, comp, density, reverb, delay, mix;

    juce::ComboBox presetBox, delayDivBox, tuneKeyBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tuneKeyAttachment;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, bypassButton { "BYPASS" }, aiButton { "IA MIX" };
    AiMixPanel aiPanel { proc };
    juce::TextButton textButton { "TEXTO" };
    TextFxPanel textPanel { proc };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayDivAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    VuMeter vu;
    LevelMeter inMeter { "IN" }, outMeter { "OUT" };

    juce::Image background;
    juce::Rectangle<int> secTune, secClean, secTone, secControl, secSpace, secMaster, mainPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AuraVocalEditor)
};
