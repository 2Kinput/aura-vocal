#pragma once
// Medidas de áudio usadas para comparar "antes" e "depois" (e calibrar o AURA).
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <algorithm>
#include <cmath>

struct AudioFeatures
{
    std::vector<float> bandDb;      // espectro médio em bandas de 1/3 de oitava (dB, relativo ao total)
    float rmsDb = 0;                // nível médio
    float peakDb = 0;
    float crestDb = 0;              // pico - RMS
    float loudP95 = 0, loudP50 = 0, loudP10 = 0;  // distribuição do nível em janelas de 50 ms (dB)
    float sideRatioDb = -100;       // energia lateral (S) relativa ao meio (M)
    float sibilanceDb = 0;          // energia 5-9 kHz relativa ao total nas janelas fortes
};

inline const std::vector<float>& bandCentres()
{
    static std::vector<float> c = [] {
        std::vector<float> v;
        for (float f = 50.0f; f < 17000.0f; f *= std::pow (2.0f, 1.0f / 3.0f)) v.push_back (f);
        return v;
    }();
    return c;
}

inline bool loadAudio (const juce::File& f, juce::AudioBuffer<float>& out, double& sr)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return false;
    sr = r->sampleRate;
    out.setSize (2, (int) r->lengthInSamples);
    r->read (&out, 0, (int) r->lengthInSamples, 0, true, true);
    if (r->numChannels == 1) out.copyFrom (1, 0, out, 0, 0, out.getNumSamples());
    return true;
}

inline AudioFeatures analyse (const juce::AudioBuffer<float>& buf, double sr)
{
    AudioFeatures a;
    const int n = buf.getNumSamples();
    const float* L = buf.getReadPointer (0);
    const float* R = buf.getReadPointer (1);

    // nível, pico, M/S
    double sq = 0, mSq = 0, sSq = 0; float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]);
        sq += 0.5 * (L[i] * L[i] + R[i] * R[i]);
        mSq += m * m; sSq += s * s;
        pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
    }
    a.rmsDb = (float) (10.0 * std::log10 (sq / n + 1e-12));
    a.peakDb = 20.0f * std::log10 (pk + 1e-9f);
    a.crestDb = a.peakDb - a.rmsDb;
    a.sideRatioDb = (float) (10.0 * std::log10 ((sSq + 1e-12) / (mSq + 1e-12)));

    // distribuição de nível (50 ms)
    const int win = (int) (0.05 * sr);
    std::vector<float> levels;
    for (int s = 0; s + win <= n; s += win)
    {
        double e = 0;
        for (int i = s; i < s + win; ++i) e += 0.5 * (L[i] * L[i] + R[i] * R[i]);
        levels.push_back ((float) (10.0 * std::log10 (e / win + 1e-12)));
    }
    if (! levels.empty())
    {
        auto sorted = levels;
        std::sort (sorted.begin(), sorted.end());
        auto pct = [&] (float p) { return sorted[(size_t) std::clamp ((int) (p * (float) sorted.size()), 0, (int) sorted.size() - 1)]; };
        a.loudP95 = pct (0.95f); a.loudP50 = pct (0.5f); a.loudP10 = pct (0.1f);
    }

    // espectro médio (FFT 4096, Hann) só nas janelas com voz (acima de P50 - 10 dB)
    constexpr int order = 12, N = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> hann (N, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<double> power (N / 2 + 1, 0.0);
    std::vector<float> data (2 * N);
    double sibE = 0, totE = 0;
    const float gate = a.loudP50 - 10.0f;
    for (int s = 0; s + N <= n; s += N / 2)
    {
        double e = 0;
        for (int i = 0; i < N; ++i) e += 0.5 * (L[s + i] * L[s + i] + R[s + i] * R[s + i]);
        if (10.0 * std::log10 (e / N + 1e-12) < gate) continue;
        std::fill (data.begin(), data.end(), 0.0f);
        for (int i = 0; i < N; ++i) data[(size_t) i] = 0.5f * (L[s + i] + R[s + i]);
        hann.multiplyWithWindowingTable (data.data(), N);
        fft.performFrequencyOnlyForwardTransform (data.data());
        double frameSib = 0, frameTot = 0;
        for (int k = 1; k <= N / 2; ++k)
        {
            const double p = (double) data[(size_t) k] * data[(size_t) k];
            power[(size_t) k] += p;
            const double f = k * sr / N;
            frameTot += p;
            if (f >= 5000 && f <= 9000) frameSib += p;
        }
        sibE += frameSib; totE += frameTot;
    }
    a.sibilanceDb = (float) (10.0 * std::log10 ((sibE + 1e-20) / (totE + 1e-20)));

    double total = 0;
    for (auto p : power) total += p;
    for (float fc : bandCentres())
    {
        const double lo = fc / std::pow (2.0, 1.0 / 6.0), hi = fc * std::pow (2.0, 1.0 / 6.0);
        double e = 0;
        for (int k = 1; k <= N / 2; ++k)
        {
            const double f = k * sr / N;
            if (f >= lo && f < hi) e += power[(size_t) k];
        }
        a.bandDb.push_back ((float) (10.0 * std::log10 ((e + 1e-20) / (total + 1e-20))));
    }
    return a;
}
