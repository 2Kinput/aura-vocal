// Gera um PNG da interface do plugin (para revisão visual sem abrir uma DAW).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 && juce::String (argv[1]) != "iapanel" ? juce::String (argv[1])
                          : argc > 3 ? juce::String (argv[3]) : juce::String ("aura_ui.png"));

    AuraVocalProcessor proc;

    // modo "iaflow <arquivo> <estilo>": simula a faixa tocando no plugin e roda a IA MIX de ponta a ponta
    if (argc > 3 && juce::String (argv[1]) == "iaflow")
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File { juce::String (argv[2]) }));
        if (! r) { std::printf ("falha ao ler\n"); return 1; }
        constexpr int block = 512;
        proc.setPlayConfigDetails (2, 2, r->sampleRate, block);
        proc.prepareToPlay (r->sampleRate, block);
        proc.startCapture();
        juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
        for (juce::int64 pos = 0; pos < r->lengthInSamples && proc.isCapturing(); pos += block)
        {
            buf.clear();
            r->read (&buf, 0, block, pos, true, true);
            proc.processBlock (buf, midi);
        }
        double sr = 0;
        auto audio = proc.takeCapture (sr);
        auto a = VocalAssistant::analyse (audio, sr);
        std::printf ("capturado %.1f s, voz %.1f s, ok=%d\n", audio.size() / sr, a.voicedSeconds, (int) a.ok);
        auto sug = VocalAssistant::suggest (a, juce::String (argv[3]).getIntValue(), sr);
        for (auto& n : sug.notes) std::printf ("  * %s\n", n.toRawUTF8());
        const float tuneBefore = proc.apvts.getRawParameterValue ("tune")->load();
        std::vector<std::pair<juce::String, float>> values;
        for (auto& it : sug.items)
        {
            if (it.title.startsWith (juce::String::fromUTF8 ("Afinação"))) it.selected = false;   // usuário desmarca a afinação
            std::printf ("  [%s] %s -> %s\n      %s\n", it.selected ? "x" : " ", it.title.toRawUTF8(), it.value.toRawUTF8(), it.why.toRawUTF8());
            if (it.selected) values.insert (values.end(), it.params.begin(), it.params.end());
        }
        values.push_back ({ "magic", 0.8f });
        proc.applyValues (values);
        std::printf ("TUNE antes %.2f / depois %.2f (desmarcado: deve ser igual)\n", tuneBefore, proc.apvts.getRawParameterValue ("tune")->load());
        for (auto* id : { "magic", "tune", "tuneKey", "clean", "deess", "clarity", "warmth", "presence", "air", "comp", "density", "reverb", "delay", "delayDiv", "input" })
            if (auto* p = proc.apvts.getParameter (id))
                std::printf ("  %-9s = %s\n", id, p->getCurrentValueAsText().toRawUTF8());
        return 0;
    }

    // modo "iapanel <arquivo>": captura a voz e abre o painel já com as sugestões
    const bool iaPanel = argc > 2 && juce::String (argv[1]) == "iapanel";
    if (iaPanel)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File { juce::String (argv[2]) }));
        if (! r) return 1;
        constexpr int block = 512;
        proc.setPlayConfigDetails (2, 2, r->sampleRate, block);
        proc.prepareToPlay (r->sampleRate, block);
        proc.startCapture();
        juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
        for (juce::int64 pos = 0; pos < r->lengthInSamples && proc.isCapturing(); pos += block)
        { buf.clear(); r->read (&buf, 0, block, pos, true, true); proc.processBlock (buf, midi); }
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    if (iaPanel)
        if (auto* panel = dynamic_cast<AiMixPanel*> (editor->findChildWithID ("aiPanel")))
        { panel->setVisible (true); panel->analyseCaptured(); }
    editor->setVisible (true);
    if (argc > 2 && juce::String (argv[2]) == "ia")
        if (auto* panel = editor->findChildWithID ("aiPanel")) panel->setVisible (true);

    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    const bool ok = png.writeImageToStream (image, stream);
    std::printf ("%s %s\n", ok ? "salvo" : "falhou", out.getFullPathName().toRawUTF8());

    editor.reset();
    return ok ? 0 : 1;
}
