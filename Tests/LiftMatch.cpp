// Calibra os knobs do AURA para reproduzir pares de referência antes/depois.
// Uso: LiftMatch <pasta com exN-antes.mp3 / exN-depois.mp3> <pasta de saída> <modo>
//   modo = 1 | 2 | 3   -> calibra um preset para aquele exemplo (imprime os valores e grava o WAV)
//   modo = eval        -> mede os presets de fábrica 1..3 indicados em evalPresets contra cada exemplo
#include "Analysis.h"
#include "../Source/VocalChain.h"
#include "../Source/Presets.h"
#include <cstdio>
#include <cstring>

struct Extra { float within10 = 0, meanDev = 0, gapFillDb = -100; };

// afinação: % de quadros a menos de 10 cents de uma nota (YIN em ~11 kHz)
static void pitchMetrics (const juce::AudioBuffer<float>& b, double sr, Extra& ex)
{
    Biquad lp1, lp2; lp1.set (Biquad::LowPass, sr, 1000, 0.54); lp2.set (Biquad::LowPass, sr, 1000, 1.31);
    const int D = std::max (1, (int) std::lround (sr / 11025.0));
    const double dsr = sr / D;
    std::vector<float> x;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float v = lp2.process (lp1.process (0.5f * (b.getSample (0, i) + b.getSample (1, i)), 0), 0);
        if (i % D == 0) x.push_back (v);
    }
    const int W = 512, hop = 128, maxTau = (int) (dsr / 70), minTau = (int) (dsr / 1000);
    int voiced = 0, within = 0; double dev = 0;
    std::vector<float> d ((size_t) maxTau + 2);
    for (size_t s = 0; s + (size_t) W <= x.size(); s += hop)
    {
        double e = 0; for (int i = 0; i < W; ++i) e += (double) x[s + (size_t) i] * x[s + (size_t) i];
        if (10 * std::log10 (e / W + 1e-12) < -50) continue;
        double run = 0;
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            double sum = 0; for (int i = 0; i < W - maxTau; ++i) { const float v = x[s + (size_t) i] - x[s + (size_t) i + (size_t) tau]; sum += v * v; }
            run += sum; d[(size_t) tau] = (float) (sum * tau / (run + 1e-12));
        }
        int t = -1;
        for (int tau = minTau; tau < maxTau; ++tau) if (d[(size_t) tau] < 0.12f) { while (tau + 1 < maxTau && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau; t = tau; break; }
        if (t < 2) continue;
        const float a = d[(size_t) t - 1], bb = d[(size_t) t], c = d[(size_t) t + 1], den = a - 2 * bb + c;
        const float f = (float) (dsr / (t + (std::abs (den) > 1e-9f ? std::clamp (0.5f * (a - c) / den, -1.0f, 1.0f) : 0.0f)));
        float cents = std::fmod (1200.0f * std::log2 (f / 440.0f), 100.0f); if (cents < -50) cents += 100; if (cents >= 50) cents -= 100;
        ++voiced; dev += std::abs (cents); if (std::abs (cents) <= 10) ++within;
    }
    ex.within10 = voiced ? (float) within / voiced : 0; ex.meanDev = voiced ? (float) (dev / voiced) : 0;
}

// nível nas pausas do "antes" relativo ao nível da voz (mostra reverb/delay preenchendo os vazios)
static float gapFill (const juce::AudioBuffer<float>& before, const juce::AudioBuffer<float>& proc, double sr)
{
    const int hop = (int) (0.05 * sr);
    auto env = [&] (const juce::AudioBuffer<float>& b) {
        std::vector<float> e;
        for (int s = 0; s + hop <= b.getNumSamples(); s += hop)
        { double sum = 0; for (int i = s; i < s + hop; ++i) { const float m = 0.5f * (b.getSample (0, i) + b.getSample (1, i)); sum += m * m; } e.push_back ((float) (10 * std::log10 (sum / hop + 1e-12))); }
        return e; };
    auto eb = env (before), ep = env (proc);
    auto sorted = eb; std::sort (sorted.begin(), sorted.end());
    const float p50 = sorted[sorted.size() / 2];
    std::vector<float> sp, gp;
    for (size_t k = 0; k < std::min (eb.size(), ep.size()); ++k) { if (eb[k] > p50 - 6) sp.push_back (ep[k]); else if (eb[k] < p50 - 30) gp.push_back (ep[k]); }
    auto med = [] (std::vector<float> v) { std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
    return (gp.size() > 5 && ! sp.empty()) ? med (gp) - med (sp) : -100.0f;
}

struct Example { juce::AudioBuffer<float> before; double sr = 44100; AudioFeatures fB, fA; Extra xA; };

struct Param { const char* name; float lo, hi, value, step; };

static void toSettings (const std::vector<Param>& p, ChainSettings& s)
{
    auto get = [&] (const char* n) { for (auto& x : p) if (std::strcmp (x.name, n) == 0) return x.value; return 0.0f; };
    s.magic = 0.8f;   // com magicScale 1.25 os knobs valem exatamente o valor otimizado
    s.tune = get ("tune"); s.tuneKey = 0;
    s.clean = get ("clean"); s.deess = get ("deess"); s.clarity = get ("clarity"); s.warmth = get ("warmth");
    s.presence = get ("presence"); s.air = get ("air"); s.comp = get ("comp"); s.density = get ("density");
    s.reverb = get ("reverb"); s.delay = get ("delay"); s.outputDb = get ("outputDb"); s.delayDiv = 2; s.bpm = 120;
}

static Voicing gVoicing;   // pode ser alterado no modo "fixo" (v.reverbRoom=..., v.reverbWidth=..., v.delayWidth=...)

static juce::AudioBuffer<float> runChain (const Example& ex, const ChainSettings& s)
{
    VocalChain chain;
    chain.voicing = gVoicing;
    constexpr int block = 512;
    chain.prepare (ex.sr, block);
    juce::AudioBuffer<float> out; out.makeCopyOf (ex.before);
    for (int pos = 0; pos < out.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, out.getNumSamples() - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
        chain.process (view, s);
    }
    return out;
}

struct Loss { float tone = 0, level = 0, dyn = 0, crest = 0, side = 0, sib = 0, pitch = 0, gap = 0; float total() const { return tone + level + dyn + crest + side + sib + pitch + gap; } };

static Loss lossFor (const Example& ex, const juce::AudioBuffer<float>& out, AudioFeatures& f, Extra& x)
{
    f = analyse (out, ex.sr);
    pitchMetrics (out, ex.sr, x);
    x.gapFillDb = gapFill (ex.before, out, ex.sr);
    Loss l;
    const auto& fc = bandCentres(); int nb = 0;
    for (size_t i = 0; i < fc.size(); ++i)
    {
        if (fc[i] < 50) continue;
        const float d = (f.bandDb[i] - ex.fB.bandDb[i]) - (ex.fA.bandDb[i] - ex.fB.bandDb[i]);
        l.tone += d * d; ++nb;
    }
    l.tone /= (float) nb;
    auto sq = [] (float v) { return v * v; };
    l.level = 0.3f * sq (f.rmsDb - ex.fA.rmsDb);
    l.crest = 0.5f * sq (f.crestDb - ex.fA.crestDb);
    l.dyn   = 1.0f * sq ((f.loudP95 - f.loudP50) - (ex.fA.loudP95 - ex.fA.loudP50));
    l.side  = 0.1f * sq (juce::jmax (-60.0f, f.sideRatioDb) - juce::jmax (-60.0f, ex.fA.sideRatioDb));
    l.sib   = 0.2f * sq (f.sibilanceDb - ex.fA.sibilanceDb);
    l.pitch = 40.0f * sq (x.within10 - ex.xA.within10);
    if (ex.xA.gapFillDb > -99 && x.gapFillDb > -99) l.gap = 0.02f * sq (juce::jlimit (-25.0f, 25.0f, x.gapFillDb - ex.xA.gapFillDb));
    return l;
}

static void writeWav (const juce::File& file, const juce::AudioBuffer<float>& b, double sr)
{
    file.getParentDirectory().createDirectory(); file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    juce::WavAudioFormat wav;
    if (auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (16)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static void printReport (const char* tag, const Example& ex, const AudioFeatures& f, const Extra& x, const Loss& l)
{
    std::printf ("%s erro %.2f | tom %.2f | RMS %.1f/%.1f | faixa %.1f/%.1f | side %.1f/%.1f | afinado %.0f%%/%.0f%% | pausas %.1f/%.1f dB\n",
                 tag, l.total(), l.tone, f.rmsDb, ex.fA.rmsDb, f.loudP95 - f.loudP50, ex.fA.loudP95 - ex.fA.loudP50,
                 f.sideRatioDb, ex.fA.sideRatioDb, x.within10 * 100, ex.xA.within10 * 100, x.gapFillDb, ex.xA.gapFillDb);
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::printf ("uso: LiftMatch <pasta> <saida> <1|2|3|eval>\n"); return 1; }
    const juce::File dir { juce::String (argv[1]) }, outDir { juce::String (argv[2]) };
    const juce::String mode (argv[3]);

    std::vector<Example> exs (3);
    for (int i = 0; i < 3; ++i)
    {
        auto& ex = exs[(size_t) i];
        juce::AudioBuffer<float> after; double srA = 0;
        if (! loadAudio (dir.getChildFile ("ex" + juce::String (i + 1) + "-antes.mp3"), ex.before, ex.sr)
            || ! loadAudio (dir.getChildFile ("ex" + juce::String (i + 1) + "-depois.mp3"), after, srA)) { std::printf ("falha ao ler\n"); return 1; }
        const int maxLen = (int) (20.0 * ex.sr);
        if (ex.before.getNumSamples() > maxLen) ex.before.setSize (2, maxLen, true);
        if (after.getNumSamples() > maxLen) after.setSize (2, maxLen, true);
        ex.fB = analyse (ex.before, ex.sr);
        ex.fA = analyse (after, srA);
        pitchMetrics (after, srA, ex.xA);
        ex.xA.gapFillDb = gapFill (ex.before, after, ex.sr);
    }

    if (mode == "eval")
    {
        // preset de fábrica correspondente a cada demo (índices definidos em Presets.h)
        for (int i = 0; i < 3; ++i)
        {
            const auto& p = factoryPresets[demoPresetIndex[i]];
            ChainSettings s;
            s.magic = p.magic; s.tune = p.tune; s.tuneKey = 0; s.clean = p.clean; s.deess = p.deess; s.clarity = p.clarity;
            s.warmth = p.warmth; s.presence = p.presence; s.air = p.air; s.comp = p.comp; s.density = p.density;
            s.reverb = p.reverb; s.delay = p.delay; s.delayDiv = p.delayDiv; s.bpm = 120;
            auto out = runChain (exs[(size_t) i], s);
            AudioFeatures f; Extra x; auto l = lossFor (exs[(size_t) i], out, f, x);
            printReport ((juce::String ("ex") + juce::String (i + 1) + " [" + juce::String::fromUTF8 (p.name) + "]").toRawUTF8(), exs[(size_t) i], f, x, l);
        }
        return 0;
    }

    const int idx = mode.getIntValue() - 1;
    if (idx < 0 || idx > 2) { std::printf ("modo invalido\n"); return 1; }
    const auto& ex = exs[(size_t) idx];

    std::vector<Param> params = {
        { "tune", 0, 1, 0.3f, 0.25f }, { "clean", 0, 1, 0.3f, 0.2f }, { "deess", 0, 1, 0.6f, 0.2f },
        { "clarity", 0, 1, 0.1f, 0.2f }, { "warmth", 0, 1, 0.3f, 0.2f }, { "presence", 0, 1, 0.1f, 0.2f },
        { "air", 0, 1, 0.8f, 0.2f }, { "comp", 0, 1, 0.9f, 0.2f }, { "density", 0, 1, 0.5f, 0.2f },
        { "reverb", 0, 1, 0.1f, 0.2f }, { "delay", 0, 1, 0.2f, 0.2f }, { "outputDb", -6, 6, 0.0f, 2.0f },
    };

    auto evaluate = [&] (bool print) -> float
    {
        ChainSettings s; toSettings (params, s);
        auto out = runChain (ex, s);
        AudioFeatures f; Extra x; auto l = lossFor (ex, out, f, x);
        if (print)
        {
            printReport ("  ", ex, f, x, l);
            writeWav (outDir.getChildFile ("ex" + juce::String (idx + 1) + "-match.wav"), out, ex.sr);
        }
        return l.total();
    };

    // modo manual: LiftMatch <pasta> <saida> <n> fixo nome=valor ...  (só mede, sem otimizar)
    if (argc > 4 && juce::String (argv[4]) == "fixo")
    {
        for (int a = 5; a < argc; ++a)
        {
            const juce::String kv (argv[a]);
            const float val = kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
            if (kv.startsWith ("v.reverbRoom="))  gVoicing.reverbRoom = val;
            if (kv.startsWith ("v.reverbWidth=")) gVoicing.reverbWidth = val;
            if (kv.startsWith ("v.delayWidth="))  gVoicing.delayWidth = val;
            if (kv.startsWith ("v.delayFeedback=")) gVoicing.delayFeedback = val;
            for (auto& p : params) if (kv.upToFirstOccurrenceOf ("=", false, false) == p.name) p.value = kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
        evaluate (true);
        return 0;
    }

    float best = evaluate (true);
    std::printf ("ex%d inicio: erro %.3f\n", idx + 1, best);
    for (int round = 0; round < 16; ++round)
    {
        bool improved = false;
        for (auto& p : params)
            for (int dir : { +1, -1 })
            {
                const float old = p.value;
                p.value = juce::jlimit (p.lo, p.hi, old + (float) dir * p.step);
                if (p.value == old) continue;
                const float e = evaluate (false);
                if (e < best - 1e-4f) { best = e; improved = true; break; }
                p.value = old;
            }
        std::printf ("rodada %d: erro %.3f\n", round + 1, best); std::fflush (stdout);
        if (! improved)
        {
            bool any = false;
            for (auto& p : params) { p.step *= 0.5f; any |= p.step > (p.hi - p.lo) * 0.02f; }
            if (! any) break;
        }
    }
    std::printf ("\nResultado ex%d:\n", idx + 1);
    for (auto& p : params) std::printf ("  %-9s %.3f\n", p.name, p.value);
    evaluate (true);
    return 0;
}
