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

    // modo "trechos": DAW simulada informando a posição; rádio entre 1 s e 2 s; salva e recarrega o projeto
    if (argc > 1 && juce::String (argv[1]) == "trechos")
    {
        struct FakeHost : juce::AudioPlayHead
        {
            double t = 0; bool playing = true;
            juce::Optional<PositionInfo> getPosition() const override
            { PositionInfo p; p.setTimeInSeconds (t); p.setIsPlaying (playing); p.setBpm (120.0); return p; }
        } host;
        const double fs = 48000; constexpr int block = 512; const int len = (int) (fs * 3);
        proc.setPlayHead (&host);
        proc.setPlayConfigDetails (2, 2, fs, block);
        proc.prepareToPlay (fs, block);
        Region rg; rg.start = 1.0; rg.end = 2.0; rg.fx.radio = true;
        proc.setRegions ({ rg });

        // salva o "projeto" e recarrega num plugin novo (como fechar e abrir o Cubase)
        juce::MemoryBlock state; proc.getStateInformation (state);
        AuraVocalProcessor reopened;
        reopened.setStateInformation (state.getData(), (int) state.getSize());
        std::printf ("trechos depois de reabrir o projeto: %d (%.1f-%.1f s, radio=%d)\n", (int) reopened.getRegions().size(),
                     reopened.getRegions().empty() ? 0.0 : reopened.getRegions()[0].start, reopened.getRegions().empty() ? 0.0 : reopened.getRegions()[0].end,
                     reopened.getRegions().empty() ? 0 : (int) reopened.getRegions()[0].fx.radio);

        juce::AudioBuffer<float> all (2, len); juce::Random rng (3);
        for (int i = 0; i < len; ++i)
        {
            const double t = i / fs; float v = 0;
            for (int h = 1; h <= 12; ++h) v += (float) std::sin (2 * juce::MathConstants<double>::pi * 180 * h * t) / h;
            v = 0.15f * (v + 0.25f * (rng.nextFloat() * 2 - 1));
            all.setSample (0, i, v); all.setSample (1, i, v);
        }
        juce::MidiBuffer midi;
        for (int pos = 0; pos < len; pos += block)
        {
            host.t = pos / fs;
            juce::AudioBuffer<float> view (all.getArrayOfWritePointers(), 2, pos, juce::jmin (block, len - pos));
            proc.processBlock (view, midi);
        }
        auto lows = [&] (double a, double z) {
            Biquad lp; lp.set (Biquad::LowPass, fs, 300, 0.707); double e = 0; int n = 0;
            for (int i = (int) (a * fs); i < (int) (z * fs); ++i) { const float l = lp.process (all.getSample (0, i), 0); e += l * l; ++n; }
            return 10 * std::log10 (e / n + 1e-12); };
        std::printf ("graves <300 Hz: antes %.1f dB | no trecho (radio) %.1f dB | depois %.1f dB\n", lows (0.4, 0.95), lows (1.2, 1.95), lows (2.3, 2.95));
        proc.setPlayHead (nullptr);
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
    if (argc > 2 && juce::String (argv[2]) == "texto")
        if (auto* panel = dynamic_cast<TextFxPanel*> (editor->findChildWithID ("textPanel")))
        {
            panel->setVisible (true);
            auto say = [] (const juce::String& s) { std::printf ("  > %s\n", s.toRawUTF8()); };
            say (panel->runCommand (juce::String::fromUTF8 ("voz de rádio"), 12.0, 15.5));
            say (panel->runCommand (juce::String::fromUTF8 ("adicione um delay")));
            say (panel->runCommand (juce::String::fromUTF8 ("dos 40 aos 44 segundos deixa a voz robótica")));
            say (panel->runCommand (juce::String::fromUTF8 ("voz grossa de monstro de 1:05 até 1:09")));
            say (panel->runCommand (juce::String::fromUTF8 ("mais brilho"), -1, -1, true));
            panel->runCommand ({}, 12.0, 15.5);   // deixa o trecho selecionado para a imagem
            std::printf ("  trechos guardados: %d\n", (int) proc.getRegions().size());
        }

    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    const bool ok = png.writeImageToStream (image, stream);
    std::printf ("%s %s\n", ok ? "salvo" : "falhou", out.getFullPathName().toRawUTF8());

    editor.reset();
    return ok ? 0 : 1;
}
