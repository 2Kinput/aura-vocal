// Testa o intérprete de comandos e os efeitos por trecho.
#include <juce_audio_basics/juce_audio_basics.h>
#include "../Source/CommandParser.h"
#include "../Source/VocalChain.h"
#include <cstdio>

static void show (const char* text, bool sel)
{
    auto r = CommandParser::parse (juce::String::fromUTF8 (text), sel);
    std::printf ("%-58s sel=%d | ok=%d trecho=%d precisaTrecho=%d limpar=%d", text, (int) sel, (int) r.understood, (int) r.regionMode, (int) r.needsRegion, (int) r.clear);
    if (r.hasTime) std::printf (" tempo=%.1f-%.1f", r.t0, r.t1);
    if (r.wholeTrack) std::printf (" musica-toda");
    std::printf ("\n      -> %s", r.said.joinIntoString (", ").toRawUTF8());
    for (auto& [k, v] : r.deltas) std::printf (" [%s %+.2f]", k.toRawUTF8(), v);
    for (auto& [k, v] : r.sets) std::printf (" [%s=%.2f]", k.toRawUTF8(), v);
    std::printf ("\n");
}

// energia abaixo de 300 Hz e acima de 4 kHz relativa ao total (dB)
static std::pair<double, double> bands (const juce::AudioBuffer<float>& b, double fs, double a, double z)
{
    Biquad lo, hi; lo.set (Biquad::LowPass, fs, 300, 0.707); hi.set (Biquad::HighPass, fs, 4000, 0.707);
    double el = 0, eh = 0, all = 0;
    for (int i = (int) (a * fs); i < (int) (z * fs); ++i)
    {
        const float x = b.getSample (0, i), l = lo.process (x, 0), h = hi.process (x, 0);
        el += l * l; eh += h * h; all += x * x;
    }
    const double n = (z - a) * fs;
    return { 10 * std::log10 (el / n + 1e-12), 10 * std::log10 (eh / n + 1e-12) };   // níveis absolutos (dBFS)
}

int main()
{
    show ("adicione um delay", true);
    show ("no corte da voz selecionado adicione um delay", false);
    show ("voz de rádio", true);
    show ("voz de radio", false);
    show ("coloca voz de telefone de 0:10 até 0:15", false);
    show ("dos 20 aos 24 segundos deixa a voz robótica", false);
    show ("voz grossa de monstro no trecho", true);
    show ("eco curto e forte", true);
    show ("reverb de igreja na música toda", false);
    show ("+3 semitons", true);
    show ("tira os efeitos desse trecho", true);
    show ("mais brilho", false);
    show ("menos grave e menos S", false);
    show ("aumente um pouco o espaço da voz", false);
    show ("deixa a voz mais seca", false);
    show ("quero a voz mais afinada e mais alta", false);
    show ("faça um bolo de chocolate", false);

    // efeitos por trecho: voz sintética de 4 s, rádio + eco entre 1 s e 2 s
    const double fs = 48000; const int len = (int) (fs * 4), block = 512;
    VocalChain chain; chain.prepare (fs, block);
    Region rg; rg.start = 1.0; rg.end = 2.0; rg.fx.radio = true; rg.fx.echo = 0.8f;
    chain.regions.count = 1; chain.regions.r[0] = rg;
    juce::AudioBuffer<float> buf (2, len);
    juce::Random rng (7);
    for (int i = 0; i < len; ++i)
    {
        const double t = i / fs;
        float v = 0; for (int h = 1; h <= 12; ++h) v += (float) std::sin (2 * juce::MathConstants<double>::pi * 180 * h * t) / h;
        v += 0.25f * (rng.nextFloat() * 2.0f - 1.0f);   // "ar"/sibilância: energia acima de 4 kHz como numa voz real
        v *= (t < 3.0) ? 0.15f : 0.0f;        // voz até 3 s; depois silêncio para ouvir o fim do eco
        buf.setSample (0, i, v); buf.setSample (1, i, v);
    }
    ChainSettings s; s.magic = 0.8f; s.reverb = 0; s.delay = 0; s.bpm = 120; s.hasTime = true;
    for (int pos = 0; pos < len; pos += block)
    {
        s.timeSec = pos / fs;
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, juce::jmin (block, len - pos));
        chain.process (view, s);
    }
    auto rms = [&] (double a, double b) { double e = 0; int n = 0; for (int i = (int) (a * fs); i < (int) (b * fs); ++i) { e += buf.getSample (0, i) * buf.getSample (0, i); ++n; } return 10 * std::log10 (e / n + 1e-12); };
    auto b1 = bands (buf, fs, 0.4, 0.95), b2 = bands (buf, fs, 1.2, 1.95), b3 = bands (buf, fs, 2.6, 2.95);
    std::printf ("\nGraves<300Hz / agudos>4kHz (dBFS absolutos):\n  antes do trecho  %.1f / %.1f\n  dentro (radio)   %.1f / %.1f\n  depois do trecho %.1f / %.1f\n",
                 b1.first, b1.second, b2.first, b2.second, b3.first, b3.second);
    std::printf ("Eco depois que a voz acaba (3 s): 3.0-3.3 s %.1f dB | 3.7-3.95 s %.1f dB\n", rms (3.0, 3.3), rms (3.7, 3.95));
    return 0;
}
