// Teste rápido da cadeia: sinal vocal sintético -> confere NaN, picos e mudança de nível.
#include <juce_audio_basics/juce_audio_basics.h>
#include "../Source/VocalChain.h"
#include "../Source/Presets.h"
#include <cstdio>

int main()
{
    const double fs = 48000.0;
    const int block = 512, seconds = 4;
    juce::Random rng (42);
    int failures = 0;

    for (int pi = 0; pi < numFactoryPresets; ++pi)
    {
        const auto& p = factoryPresets[pi];
        VocalChain chain;
        chain.prepare (fs, block);

        ChainSettings s;
        s.magic = p.magic; s.clean = p.clean; s.deess = p.deess; s.clarity = p.clarity;
        s.warmth = p.warmth; s.presence = p.presence; s.air = p.air; s.comp = p.comp;
        s.density = p.density; s.reverb = p.reverb; s.delay = p.delay; s.delayDiv = p.delayDiv;

        juce::AudioBuffer<float> buf (2, block);
        double inSq = 0, outSq = 0; float outPeak = 0; bool bad = false;
        long n = 0;

        for (int b = 0; b < (int) (seconds * fs) / block; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                const double t = (double) (n + i) / fs;
                // "voz": fundamental 180 Hz + harmônicos, com sílabas e chiado de "s"
                const float env = (float) (0.5 + 0.5 * std::sin (2 * juce::MathConstants<double>::pi * 3.0 * t));
                float v = 0.0f;
                for (int h = 1; h <= 8; ++h)
                    v += (float) std::sin (2 * juce::MathConstants<double>::pi * 180.0 * h * t) / (float) h;
                v *= 0.15f * env;
                v += (rng.nextFloat() * 2 - 1) * (std::fmod (t, 1.0) > 0.8 ? 0.08f : 0.003f);
                buf.setSample (0, i, v);
                buf.setSample (1, i, v);
                inSq += v * v;
            }
            n += block;
            chain.process (buf, s);
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float y = buf.getSample (ch, i);
                    if (! std::isfinite (y)) bad = true;
                    outPeak = juce::jmax (outPeak, std::abs (y));
                    if (ch == 0) outSq += y * y;
                }
        }

        const double inRms = std::sqrt (inSq / n), outRms = std::sqrt (outSq / n);
        const bool ok = ! bad && outPeak <= 0.95f && outRms > inRms * 0.3;
        if (! ok) ++failures;
        std::printf ("%-20s  pico %.3f  RMS in %.3f out %.3f  GR %.1f dB  %s\n",
                     p.name, outPeak, inRms, outRms, chain.reductionDb.load(), ok ? "OK" : "FALHOU");
    }

    // bypass deve devolver o sinal intacto
    {
        VocalChain chain; chain.prepare (fs, block);
        ChainSettings s; s.bypass = true;
        juce::AudioBuffer<float> buf (2, block), ref (2, block);
        float maxDiff = 0;
        for (int b = 0; b < 40; ++b)
        {
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < 2; ++ch) buf.setSample (ch, i, rng.nextFloat() * 0.5f - 0.25f);
            ref.makeCopyOf (buf);
            chain.process (buf, s);
            if (b > 10)
                for (int i = 0; i < block; ++i)
                    maxDiff = juce::jmax (maxDiff, std::abs (buf.getSample (0, i) - ref.getSample (0, i)));
        }
        std::printf ("Bypass: diferença máxima %.6f  %s\n", maxDiff, maxDiff < 1e-5f ? "OK" : "FALHOU");
        if (maxDiff >= 1e-5f) ++failures;
    }

    std::printf ("%s\n", failures == 0 ? "TODOS OK" : "HOUVE FALHAS");
    return failures;
}
