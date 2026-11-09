// Calibra o AURA contra pares de referência antes/depois.
// Uso: LiftMatch <pasta com exN-antes.mp3 / exN-depois.mp3> [pasta de saída para WAVs]
#include "Analysis.h"
#include "../Source/VocalChain.h"
#include "../Source/Presets.h"
#include <cstdio>
#include <functional>

struct Example
{
    juce::AudioBuffer<float> before;
    double sr = 44100;
    AudioFeatures fBefore, fAfter;
};

struct Param
{
    const char* name;
    float lo, hi, value, step;
    bool logScale;
};

static void applyParams (const std::vector<Param>& p, ChainSettings& s, Voicing& v)
{
    auto get = [&] (const char* n) { for (auto& x : p) if (std::strcmp (x.name, n) == 0) return x.value; jassertfalse; return 0.0f; };
    s.magic = 0.8f;   // com magicScale 1.25 os knobs valem exatamente o valor otimizado
    s.clean = get ("clean"); s.deess = get ("deess"); s.clarity = get ("clarity"); s.warmth = get ("warmth");
    s.presence = get ("presence"); s.air = get ("air"); s.comp = get ("comp"); s.density = get ("density");
    s.reverb = get ("reverb"); s.delay = get ("delay"); s.outputDb = get ("outputDb");
    s.delayDiv = 2; s.bpm = 120;
    v.clarityHz = get ("clarityHz"); v.warmthHz = get ("warmthHz"); v.presenceHz = get ("presenceHz");
    v.airHz = get ("airHz"); v.airQ = get ("airQ"); v.levelTargetDb = get ("levelTargetDb");
}

static juce::AudioBuffer<float> runChain (const Example& ex, const ChainSettings& s, const Voicing& v)
{
    VocalChain chain;
    chain.voicing = v;
    constexpr int block = 512;
    chain.prepare (ex.sr, block);
    juce::AudioBuffer<float> out;
    out.makeCopyOf (ex.before);
    for (int pos = 0; pos < out.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, out.getNumSamples() - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
        chain.process (view, s);
    }
    return out;
}

struct LossParts { float tone = 0, level = 0, crest = 0, dyn = 0, noise = 0, side = 0, sib = 0; float total() const { return tone + level + crest + dyn + noise + side + sib; } };

static LossParts lossFor (const Example& ex, const AudioFeatures& o)
{
    LossParts l;
    const auto& fc = bandCentres();
    int nb = 0;
    for (size_t i = 0; i < fc.size(); ++i)
    {
        if (fc[i] < 80.0f) continue;
        const float ours = o.bandDb[i] - ex.fBefore.bandDb[i];
        const float ref  = ex.fAfter.bandDb[i] - ex.fBefore.bandDb[i];
        l.tone += (ours - ref) * (ours - ref);
        ++nb;
    }
    l.tone /= (float) nb;
    auto sq = [] (float d) { return d * d; };
    l.level = 0.3f  * sq (o.rmsDb - ex.fAfter.rmsDb);
    l.crest = 0.5f  * sq (o.crestDb - ex.fAfter.crestDb);
    l.dyn   = 1.0f  * sq ((o.loudP95 - o.loudP50) - (ex.fAfter.loudP95 - ex.fAfter.loudP50));
    l.noise = 0.05f * sq ((o.loudP50 - o.loudP10) - (ex.fAfter.loudP50 - ex.fAfter.loudP10));
    l.side  = 0.05f * sq (juce::jmax (-60.0f, o.sideRatioDb) - juce::jmax (-60.0f, ex.fAfter.sideRatioDb));
    l.sib   = 0.2f  * sq (o.sibilanceDb - ex.fAfter.sibilanceDb);
    return l;
}

int main (int argc, char** argv)
{
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::String ("."));
    const juce::File outDir (argc > 2 ? juce::String (argv[2]) : juce::String ());

    std::vector<Example> examples (3);
    for (int i = 0; i < 3; ++i)
    {
        auto& ex = examples[(size_t) i];
        juce::AudioBuffer<float> after; double srB = 0;
        if (! loadAudio (dir.getChildFile ("ex" + juce::String (i + 1) + "-antes.mp3"), ex.before, ex.sr)
            || ! loadAudio (dir.getChildFile ("ex" + juce::String (i + 1) + "-depois.mp3"), after, srB))
        { std::printf ("falha ao ler\n"); return 1; }
        // usa no máximo 20 s de cada exemplo para acelerar
        const int maxLen = (int) (20.0 * ex.sr);
        if (ex.before.getNumSamples() > maxLen) ex.before.setSize (2, maxLen, true);
        if (after.getNumSamples() > maxLen) after.setSize (2, maxLen, true);
        ex.fBefore = analyse (ex.before, ex.sr);
        ex.fAfter  = analyse (after, srB);
    }

    // Modo "eval": mede o preset Padrão de fábrica (com o voicing atual) contra as referências
    if (argc > 3 && juce::String (argv[3]) == "eval")
    {
        const auto& p = factoryPresets[0];
        ChainSettings s;
        s.magic = p.magic; s.clean = p.clean; s.deess = p.deess; s.clarity = p.clarity; s.warmth = p.warmth;
        s.presence = p.presence; s.air = p.air; s.comp = p.comp; s.density = p.density;
        s.reverb = p.reverb; s.delay = p.delay; s.delayDiv = p.delayDiv; s.bpm = 120;
        float total = 0;
        for (size_t i = 0; i < examples.size(); ++i)
        {
            auto out = runChain (examples[i], s, Voicing());
            auto f = analyse (out, examples[i].sr);
            auto l = lossFor (examples[i], f);
            total += l.total();
            const auto& r = examples[i].fAfter;
            std::printf ("ex%d  erro %.2f (tom %.2f) | RMS %.1f/%.1f  pico %.1f/%.1f  crest %.1f/%.1f  faixa %.1f/%.1f  side %.1f/%.1f  sibil %.1f/%.1f\n",
                         (int) i + 1, l.total(), l.tone, f.rmsDb, r.rmsDb, f.peakDb, r.peakDb, f.crestDb, r.crestDb,
                         f.loudP95 - f.loudP50, r.loudP95 - r.loudP50, f.sideRatioDb, r.sideRatioDb, f.sibilanceDb, r.sibilanceDb);
            if (outDir != juce::File())
            {
                outDir.createDirectory();
                auto file = outDir.getChildFile ("ex" + juce::String ((int) i + 1) + "-aura-padrao.wav");
                file.deleteFile();
                std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
                juce::WavAudioFormat wav;
                if (auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (examples[i].sr).withNumChannels (2).withBitsPerSample (16)))
                    w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
            }
        }
        std::printf ("erro total do Padrão: %.2f (calibração: 23.97, AURA antigo: 61.88)\n", total);
        return 0;
    }

    std::vector<Param> params = {
        { "clean",    0, 1, 0.5f, 0.2f, false }, { "deess",    0, 1, 0.4f, 0.2f, false },
        { "clarity",  0, 1, 0.4f, 0.2f, false }, { "warmth",   0, 1, 0.4f, 0.2f, false },
        { "presence", 0, 1, 0.3f, 0.2f, false }, { "air",      0, 1, 0.6f, 0.2f, false },
        { "comp",     0, 1, 0.6f, 0.2f, false }, { "density",  0, 1, 0.3f, 0.2f, false },
        { "reverb",   0, 1, 0.3f, 0.2f, false }, { "delay",    0, 1, 0.1f, 0.2f, false },
        { "outputDb", -6, 12, 3.0f, 3.0f, false },
        { "clarityHz", 500, 3000, 1400, 0.25f, true }, { "warmthHz", 100, 400, 220, 0.25f, true },
        { "presenceHz", 2500, 7000, 4500, 0.2f, true }, { "airHz", 4000, 12000, 8000, 0.2f, true },
        { "airQ", 0.35f, 1.0f, 0.5f, 0.15f, false }, { "levelTargetDb", -26, -14, -20, 2.0f, false },
    };

    auto evaluate = [&] (bool print) -> float
    {
        ChainSettings s; Voicing v;
        applyParams (params, s, v);
        float total = 0;
        for (size_t i = 0; i < examples.size(); ++i)
        {
            auto out = runChain (examples[i], s, v);
            auto f = analyse (out, examples[i].sr);
            auto l = lossFor (examples[i], f);
            total += l.total();
            if (print)
            {
                std::printf ("  ex%d  tom %.2f  nivel %.2f  crest %.2f  dinam %.2f  ruido %.2f  estereo %.2f  sibil %.2f | RMS %.1f/%.1f  crest %.1f/%.1f  faixa %.1f/%.1f  side %.1f/%.1f\n",
                             (int) i + 1, l.tone, l.level, l.crest, l.dyn, l.noise, l.side, l.sib,
                             f.rmsDb, examples[i].fAfter.rmsDb, f.crestDb, examples[i].fAfter.crestDb,
                             f.loudP95 - f.loudP50, examples[i].fAfter.loudP95 - examples[i].fAfter.loudP50,
                             f.sideRatioDb, examples[i].fAfter.sideRatioDb);
                if (outDir != juce::File())
                {
                    outDir.createDirectory();
                    auto file = outDir.getChildFile ("ex" + juce::String ((int) i + 1) + "-aura.wav");
                    file.deleteFile();
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
                    if (auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (examples[i].sr).withNumChannels (2).withBitsPerSample (16)))
                        w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
                }
            }
        }
        return total;
    };

    float best = evaluate (true);
    std::printf ("inicio: erro %.3f\n", best);

    // descida por coordenadas com passo adaptativo
    for (int round = 0; round < 14; ++round)
    {
        bool improved = false;
        for (auto& p : params)
        {
            for (int dir : { +1, -1 })
            {
                const float old = p.value;
                p.value = p.logScale ? old * std::pow (2.0f, (float) dir * p.step) : old + (float) dir * p.step;
                p.value = juce::jlimit (p.lo, p.hi, p.value);
                if (p.value == old) continue;
                const float e = evaluate (false);
                if (e < best - 1e-4f) { best = e; improved = true; break; }
                p.value = old;
            }
        }
        std::printf ("rodada %d: erro %.3f\n", round + 1, best);
        if (! improved)
        {
            bool anyLarge = false;
            for (auto& p : params) { p.step *= 0.5f; anyLarge |= p.step > (p.logScale ? 0.02f : (p.hi - p.lo) * 0.01f); }
            if (! anyLarge) break;
        }
        std::fflush (stdout);
    }

    std::printf ("\nResultado:\n");
    for (auto& p : params) std::printf ("  %-14s %.3f\n", p.name, p.value);
    std::printf ("erro final %.3f\n", evaluate (true));
    return 0;
}
