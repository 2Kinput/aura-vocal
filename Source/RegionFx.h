#pragma once
// Efeitos por trecho: efeitos que só entram entre dois tempos da música (em segundos da linha do tempo).
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>
#include "Biquad.h"

struct RegionEffect
{
    bool radio = false;      // voz de rádio (banda estreita, saturada)
    bool phone = false;      // voz de telefone (ainda mais estreita, mono, áspera)
    bool robot = false;      // afinação robótica (autotune no máximo)
    float echo = 0.0f;       // eco/delay que repete depois do trecho (0..1)
    int echoDiv = 0;         // 0 = 1/4, 1 = 1/8, 2 = 1/8 pontuada, 3 = 1/2
    float reverb = 0.0f;     // reverb extra no trecho (0..1)
    float pitch = 0.0f;      // mudança de tom em semitons (-12..+12)

    bool empty() const { return ! radio && ! phone && ! robot && echo <= 0 && reverb <= 0 && std::abs (pitch) < 0.01f; }
};

struct Region
{
    double start = 0, end = 0;   // segundos
    RegionEffect fx;
};

constexpr int maxRegions = 32;

struct RegionList
{
    int count = 0;
    std::array<Region, maxRegions> r {};

    bool needsTuner() const
    {
        for (int i = 0; i < count; ++i) if (r[(size_t) i].fx.robot || std::abs (r[(size_t) i].fx.pitch) > 0.01f) return true;
        return false;
    }
};

// Processamento dos efeitos por trecho, amostra a amostra, com transições suaves
class RegionProcessor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto* b : { &rHP1, &rHP2, &rLP1, &rLP2 }) b->reset();
        rHP1.set (Biquad::HighPass, fs, 450.0, 0.707); rHP2.set (Biquad::HighPass, fs, 450.0, 0.707);
        rLP1.set (Biquad::LowPass, fs, 3000.0, 0.707); rLP2.set (Biquad::LowPass, fs, 3000.0, 0.707); rLP3.set (Biquad::LowPass, fs, 3000.0, 0.707);
        rMid.set (Biquad::Peak, fs, 1500.0, 0.8, 5.0);
        pHP1.set (Biquad::HighPass, fs, 700.0, 0.9); pHP2.set (Biquad::HighPass, fs, 700.0, 0.9);
        pLP1.set (Biquad::LowPass, fs, 2600.0, 0.9); pLP2.set (Biquad::LowPass, fs, 2600.0, 0.9); pLP3.set (Biquad::LowPass, fs, 2600.0, 0.9);
        echoHP.set (Biquad::HighPass, fs, 250.0, 0.707);
        echoLP.set (Biquad::LowPass, fs, 5000.0, 0.707);
        echoLine.assign ((size_t) (fs * 2.5) + 4, 0.0f);
        slew = 1.0f - std::exp (-1.0f / (0.020f * (float) fs));
        reset();
    }

    void reset()
    {
        for (auto* b : { &rHP1, &rHP2, &rLP1, &rLP2, &rLP3, &rMid, &pHP1, &pHP2, &pLP1, &pLP2, &pLP3, &echoHP, &echoLP }) b->reset();
        std::fill (echoLine.begin(), echoLine.end(), 0.0f);
        echoPos = 0; radioE = phoneE = robotE = echoE = reverbE = pitchE = 0.0f;
    }

    // atualiza os envelopes para o tempo t (segundos); sem posição da música, tudo desliga
    void update (const RegionList& list, double t, bool hasTime)
    {
        RegionEffect target;
        if (hasTime)
            for (int i = 0; i < list.count; ++i)
            {
                const auto& rg = list.r[(size_t) i];
                if (t >= rg.start && t < rg.end)
                {
                    target.radio |= rg.fx.radio; target.phone |= rg.fx.phone; target.robot |= rg.fx.robot;
                    if (rg.fx.echo > target.echo) { target.echo = rg.fx.echo; target.echoDiv = rg.fx.echoDiv; }
                    target.reverb = std::max (target.reverb, rg.fx.reverb);
                    if (std::abs (rg.fx.pitch) > std::abs (target.pitch)) target.pitch = rg.fx.pitch;
                }
            }
        if (target.echo > 0) echoDiv = target.echoDiv;
        radioE  += ((target.radio ? 1.0f : 0.0f) - radioE) * slew;
        phoneE  += ((target.phone ? 1.0f : 0.0f) - phoneE) * slew;
        robotE  += ((target.robot ? 1.0f : 0.0f) - robotE) * slew;
        echoE   += (target.echo - echoE) * slew;
        reverbE += (target.reverb - reverbE) * slew;
        pitchE  += (target.pitch - pitchE) * slew;
    }

    float robotAmount() const { return robotE; }
    float pitchSemis() const  { return pitchE; }
    float reverbSend() const  { return reverbE; }

    // rádio / telefone (no lugar)
    void colour (float* x, int numChannels)
    {
        if (radioE > 0.001f)
            for (int ch = 0; ch < numChannels; ++ch)
            {
                float v = rHP2.process (rHP1.process (x[ch], ch), ch);
                v = std::tanh (v * 2.0f) * 0.7f;                        // satura antes de estreitar (como um alto-falante pequeno)
                v = rMid.process (rLP3.process (rLP2.process (rLP1.process (v, ch), ch), ch), ch);
                x[ch] += radioE * (v - x[ch]);
            }
        if (phoneE > 0.001f)
        {
            float mono = 0; for (int ch = 0; ch < numChannels; ++ch) mono += x[ch]; mono /= (float) numChannels;
            float v = pHP2.process (pHP1.process (mono, 0), 0);
            v = std::tanh (v * 6.0f) * 0.45f;
            v = pLP3.process (pLP2.process (pLP1.process (v, 0), 0), 0);
            for (int ch = 0; ch < numChannels; ++ch) x[ch] += phoneE * (v - x[ch]);
        }
    }

    // eco: só entra o que passa durante o trecho; as repetições continuam depois
    void echo (float* x, int numChannels, double bpm)
    {
        static constexpr float beats[] = { 1.0f, 0.5f, 0.75f, 2.0f };
        const int size = (int) echoLine.size();
        const float d = std::min ((float) size - 4.0f, (float) (60.0 / std::clamp (bpm, 30.0, 300.0) * beats[std::clamp (echoDiv, 0, 3)] * fs));
        float rp = (float) echoPos - d; while (rp < 0) rp += (float) size;
        const int i0 = (int) rp; const float fr = rp - (float) i0;
        const float delayed = echoLine[(size_t) i0] + fr * (echoLine[(size_t) ((i0 + 1) % size)] - echoLine[(size_t) i0]);
        float mono = 0; for (int ch = 0; ch < numChannels; ++ch) mono += x[ch]; mono /= (float) numChannels;
        const float fb = echoLP.process (echoHP.process (delayed, 0), 0);
        echoLine[(size_t) echoPos] = mono * echoE + 0.5f * fb;
        echoPos = (echoPos + 1) % size;
        for (int ch = 0; ch < numChannels; ++ch) x[ch] += delayed * 0.9f;
    }

private:
    double fs = 44100;
    float slew = 0.001f;
    Biquad rHP1, rHP2, rLP1, rLP2, rLP3, rMid, pHP1, pHP2, pLP1, pLP2, pLP3, echoHP, echoLP;
    std::vector<float> echoLine;
    int echoPos = 0, echoDiv = 0;
    float radioE = 0, phoneE = 0, robotE = 0, echoE = 0, reverbE = 0, pitchE = 0;
};
