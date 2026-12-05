#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace
{
    juce::String percentText (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
    juce::String dbText (float v, int)      { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String magicText (float v, int)   { return juce::String (v * 10.0f, 1); }

    std::unique_ptr<juce::AudioParameterFloat> amount (const char* id, const char* name, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (percentText));
    }

    std::unique_ptr<juce::AudioParameterFloat> gainDb (const char* id, const char* name);
}

juce::StringArray tuneKeyNames()
{
    juce::StringArray names { juce::String::fromUTF8 ("Cromático") };
    for (auto* n : { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" })
    {
        names.add (juce::String (n) + " maior");
        names.add (juce::String (n) + " menor");
    }
    return names;
}

namespace
{
    std::unique_ptr<juce::AudioParameterFloat> gainDb (const char* id, const char* name)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withLabel ("dB"));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout AuraVocalProcessor::createLayout()
{
    const auto& p = factoryPresets[0];
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (gainDb (ParamIDs::input, "Input"));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::magic, 1 }, "Magic", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), p.magic,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (magicText)));
    layout.add (amount (ParamIDs::tune,     "Tune",     p.tune));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::tuneKey, 1 }, "Tune Key", tuneKeyNames(), 0));
    layout.add (amount (ParamIDs::clean,    "Clean",    p.clean));
    layout.add (amount (ParamIDs::deess,    "De-Ess",   p.deess));
    layout.add (amount (ParamIDs::clarity,  "Clarity",  p.clarity));
    layout.add (amount (ParamIDs::warmth,   "Warmth",   p.warmth));
    layout.add (amount (ParamIDs::presence, "Presence", p.presence));
    layout.add (amount (ParamIDs::air,      "Air",      p.air));
    layout.add (amount (ParamIDs::comp,     "Comp",     p.comp));
    layout.add (amount (ParamIDs::density,  "Density",  p.density));
    layout.add (amount (ParamIDs::reverb,   "Reverb",   p.reverb));
    layout.add (amount (ParamIDs::delay,    "Delay",    p.delay));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::delayDiv, 1 }, "Delay Time",
        juce::StringArray { "1/4", "1/8", "1/8 D", "1/16" }, p.delayDiv));
    layout.add (gainDb (ParamIDs::output, "Output"));
    layout.add (amount (ParamIDs::mix, "Mix", 1.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));

    return layout;
}

AuraVocalProcessor::AuraVocalProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AURA", createLayout())
{
}

bool AuraVocalProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void AuraVocalProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    capturing.store (false);
    currentSampleRate = sampleRate;
    captureBuffer.assign ((size_t) (captureSeconds * sampleRate), 0.0f);
    captureWrite.store (0);
    chain.prepare (sampleRate, samplesPerBlock);
}

void AuraVocalProcessor::startCapture()
{
    captureWrite.store (0);
    captureLevel.store (0.0f);
    capturing.store (! captureBuffer.empty());
}

float AuraVocalProcessor::captureProgress() const
{
    return captureBuffer.empty() ? 0.0f : (float) captureWrite.load() / (float) captureBuffer.size();
}

std::vector<float> AuraVocalProcessor::takeCapture (double& sampleRateOut)
{
    capturing.store (false);
    sampleRateOut = currentSampleRate;
    const int n = juce::jmin (captureWrite.load(), (int) captureBuffer.size());
    return std::vector<float> (captureBuffer.begin(), captureBuffer.begin() + n);
}

std::vector<Region> AuraVocalProcessor::getRegions() const { return regionsUi; }

void AuraVocalProcessor::setRegions (const std::vector<Region>& r)
{
    regionsUi = r;
    std::sort (regionsUi.begin(), regionsUi.end(), [] (const Region& a, const Region& b) { return a.start < b.start; });
    if ((int) regionsUi.size() > maxRegions) regionsUi.resize ((size_t) maxRegions);
    RegionList list;
    list.count = (int) regionsUi.size();
    for (size_t i = 0; i < regionsUi.size(); ++i) list.r[i] = regionsUi[i];
    const juce::SpinLock::ScopedLockType lock (regionLock);
    regionsShared = list;
}

void AuraVocalProcessor::applyValues (const std::vector<std::pair<juce::String, float>>& values)
{
    for (auto& [id, value] : values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

void AuraVocalProcessor::applyMix (const ChainSettings& s)
{
    auto set = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    set (ParamIDs::input,    s.inputDb);
    set (ParamIDs::magic,    s.magic);
    set (ParamIDs::tune,     s.tune);
    set (ParamIDs::tuneKey,  (float) s.tuneKey);
    set (ParamIDs::clean,    s.clean);
    set (ParamIDs::deess,    s.deess);
    set (ParamIDs::clarity,  s.clarity);
    set (ParamIDs::warmth,   s.warmth);
    set (ParamIDs::presence, s.presence);
    set (ParamIDs::air,      s.air);
    set (ParamIDs::comp,     s.comp);
    set (ParamIDs::density,  s.density);
    set (ParamIDs::reverb,   s.reverb);
    set (ParamIDs::delay,    s.delay);
    set (ParamIDs::delayDiv, (float) s.delayDiv);
    set (ParamIDs::output,   s.outputDb);
    set (ParamIDs::mix,      s.mix);
}

void AuraVocalProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    // IA MIX: guarda a voz que entra (antes do processamento)
    if (capturing.load())
    {
        const int numCh = juce::jmin (2, buffer.getNumChannels());
        int w = captureWrite.load();
        const int cap = (int) captureBuffer.size();
        float pk = captureLevel.load() * 0.9f;
        for (int i = 0; i < buffer.getNumSamples() && w < cap; ++i)
        {
            float m = 0.0f;
            for (int ch = 0; ch < numCh; ++ch) m += buffer.getSample (ch, i);
            m /= (float) juce::jmax (1, numCh);
            captureBuffer[(size_t) w++] = m;
            pk = juce::jmax (pk, std::abs (m));
        }
        captureLevel.store (pk);
        captureWrite.store (w);
        if (w >= cap) capturing.store (false);
    }

    double timeSec = 0.0;
    bool hasTime = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) lastBpm = *bpm;
            if (auto t = pos->getTimeInSeconds())
            {
                timeSec = *t;
                hasTime = pos->getIsPlaying() || pos->getIsRecording();
                lastHostTime.store (timeSec);
            }
            lastHostPlaying.store (pos->getIsPlaying());
        }

    {   // trechos: copia sem travar o áudio (se a interface estiver escrevendo, usa a cópia anterior)
        const juce::SpinLock::ScopedTryLockType lock (regionLock);
        if (lock.isLocked()) chain.regions = regionsShared;
    }

    ChainSettings s;
    s.inputDb  = get (ParamIDs::input);
    s.magic    = get (ParamIDs::magic);
    s.tune     = get (ParamIDs::tune);
    s.tuneKey  = (int) get (ParamIDs::tuneKey);
    s.clean    = get (ParamIDs::clean);
    s.deess    = get (ParamIDs::deess);
    s.clarity  = get (ParamIDs::clarity);
    s.warmth   = get (ParamIDs::warmth);
    s.presence = get (ParamIDs::presence);
    s.air      = get (ParamIDs::air);
    s.comp     = get (ParamIDs::comp);
    s.density  = get (ParamIDs::density);
    s.reverb   = get (ParamIDs::reverb);
    s.delay    = get (ParamIDs::delay);
    s.delayDiv = (int) get (ParamIDs::delayDiv);
    s.outputDb = get (ParamIDs::output);
    s.mix      = get (ParamIDs::mix);
    s.bypass   = get (ParamIDs::bypass) > 0.5f;
    s.bpm      = lastBpm;
    s.timeSec  = timeSec;
    s.hasTime  = hasTime;

    chain.process (buffer, s);
}

int AuraVocalProcessor::getNumPrograms() { return numFactoryPresets; }

const juce::String AuraVocalProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, numFactoryPresets))
        return juce::String::fromUTF8 (factoryPresets[index].name);
    return {};
}

void AuraVocalProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numFactoryPresets))
        return;

    currentPreset = index;
    const auto& p = factoryPresets[index];

    auto set = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };

    set (ParamIDs::magic,    p.magic);
    set (ParamIDs::tune,     p.tune);
    set (ParamIDs::clean,    p.clean);
    set (ParamIDs::deess,    p.deess);
    set (ParamIDs::clarity,  p.clarity);
    set (ParamIDs::warmth,   p.warmth);
    set (ParamIDs::presence, p.presence);
    set (ParamIDs::air,      p.air);
    set (ParamIDs::comp,     p.comp);
    set (ParamIDs::density,  p.density);
    set (ParamIDs::reverb,   p.reverb);
    set (ParamIDs::delay,    p.delay);
    set (ParamIDs::delayDiv, (float) p.delayDiv);
}

void AuraVocalProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    juce::ValueTree regs ("REGIONS");
    for (auto& rg : regionsUi)
    {
        juce::ValueTree n ("REGION");
        n.setProperty ("start", rg.start, nullptr); n.setProperty ("end", rg.end, nullptr);
        n.setProperty ("radio", rg.fx.radio, nullptr); n.setProperty ("phone", rg.fx.phone, nullptr); n.setProperty ("robot", rg.fx.robot, nullptr);
        n.setProperty ("echo", rg.fx.echo, nullptr); n.setProperty ("echoDiv", rg.fx.echoDiv, nullptr);
        n.setProperty ("reverb", rg.fx.reverb, nullptr); n.setProperty ("pitch", rg.fx.pitch, nullptr);
        regs.appendChild (n, nullptr);
    }
    if (auto old = state.getChildWithName ("REGIONS"); old.isValid()) state.removeChild (old, nullptr);
    state.appendChild (regs, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AuraVocalProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, numFactoryPresets - 1, (int) state.getProperty ("preset", 0));
            std::vector<Region> loaded;
            for (auto n : state.getChildWithName ("REGIONS"))
            {
                Region rg;
                rg.start = n.getProperty ("start", 0.0); rg.end = n.getProperty ("end", 0.0);
                rg.fx.radio = n.getProperty ("radio", false); rg.fx.phone = n.getProperty ("phone", false); rg.fx.robot = n.getProperty ("robot", false);
                rg.fx.echo = (float) (double) n.getProperty ("echo", 0.0); rg.fx.echoDiv = n.getProperty ("echoDiv", 0);
                rg.fx.reverb = (float) (double) n.getProperty ("reverb", 0.0); rg.fx.pitch = (float) (double) n.getProperty ("pitch", 0.0);
                if (rg.end > rg.start) loaded.push_back (rg);
            }
            setRegions (loaded);
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* AuraVocalProcessor::createEditor()
{
    return new AuraVocalEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AuraVocalProcessor();
}
