// Carrega o VST3 instalado (como uma DAW) e processa arquivos de áudio com um preset.
// Uso: HostRender <plugin.vst3> <preset> <saida.wav> <entrada1> [entrada2 ...]
//      (com várias entradas, a saída é usada como prefixo: <saida>-1.wav, -2.wav...)
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

int main (int argc, char** argv)
{
    if (argc < 5) { std::printf ("uso: HostRender <plugin.vst3> <preset> <saida> <entradas...>\n"); return 1; }
    juce::ScopedJuceInitialiser_GUI gui;

    juce::AudioPluginFormatManager fm;
    juce::addDefaultFormatsToManager (fm);
    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (found, juce::String (argv[1]));
    if (found.isEmpty()) { std::printf ("plugin nao encontrado\n"); return 1; }
    std::printf ("plugin: %s %s (%s)\n", found[0]->name.toRawUTF8(), found[0]->version.toRawUTF8(), found[0]->manufacturerName.toRawUTF8());

    juce::AudioFormatManager afm;
    afm.registerBasicFormats();
    const int preset = juce::String (argv[2]).getIntValue();
    const juce::File outBase { juce::String (argv[3]) };

    for (int a = 4; a < argc; ++a)
    {
        const juce::File inFile { juce::String (argv[a]) };
        std::unique_ptr<juce::AudioFormatReader> reader (afm.createReaderFor (inFile));
        if (reader == nullptr) { std::printf ("falha ao ler %s\n", argv[a]); return 1; }
        const double sr = reader->sampleRate;
        const int len = (int) reader->lengthInSamples, tail = (int) (3.0 * sr);
        juce::AudioBuffer<float> buf (2, len + tail);
        buf.clear();
        reader->read (&buf, 0, len, 0, true, true);
        if (reader->numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, len);

        juce::String err;
        constexpr int block = 512;
        auto plugin = fm.createPluginInstance (*found[0], sr, block, err);
        if (plugin == nullptr) { std::printf ("falha ao abrir plugin: %s\n", err.toRawUTF8()); return 1; }
        plugin->setPlayConfigDetails (2, 2, sr, block);
        plugin->prepareToPlay (sr, block);
        plugin->setCurrentProgram (preset);
        std::printf ("preset: %s\n", plugin->getProgramName (plugin->getCurrentProgram()).toRawUTF8());

        juce::MidiBuffer midi;
        for (int pos = 0; pos < buf.getNumSamples(); pos += block)
        {
            const int n = juce::jmin (block, buf.getNumSamples() - pos);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, n);
            plugin->processBlock (view, midi);
        }
        plugin->releaseResources();

        const auto outFile = argc > 5 ? outBase.getSiblingFile (outBase.getFileNameWithoutExtension() + "-" + juce::String (a - 3) + ".wav") : outBase;
        outFile.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = outFile.createOutputStream();
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        if (writer == nullptr) { std::printf ("falha ao gravar\n"); return 1; }
        writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
        std::printf ("ok: %s -> %s\n", inFile.getFileName().toRawUTF8(), outFile.getFullPathName().toRawUTF8());
    }
    return 0;
}
