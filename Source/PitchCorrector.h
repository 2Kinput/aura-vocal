#pragma once
#include <cmath>
#include <vector>
#include <algorithm>
#include "Biquad.h"

// Afinação automática (estilo "auto-tune"):
//  - detecta a frequência fundamental com YIN num sinal reduzido para ~11-12 kHz (leve);
//  - calcula quantos semitons faltam para a nota permitida mais próxima (cromático ou tom maior/menor);
//  - corrige com um deslocador de pitch de duas leituras cruzadas numa linha de atraso.
// "amount" 0..1: 0 = desligado, valores altos = correção rápida (efeito robótico no máximo).
class PitchCorrector
{
public:
    // key: 0 = cromático; 1..24 = (C maior, C menor, C# maior, C# menor, ...)
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        decim = std::max (1, (int) std::lround (fs / 11025.0));
        dfs = fs / decim;
        lp1.set (Biquad::LowPass, fs, 1000.0, 0.54); lp2.set (Biquad::LowPass, fs, 1000.0, 1.31);
        detBuf.assign (detSize, 0.0f);
        winLen = (int) std::lround (0.040 * fs);
        lockCoef = (float) (1.0 - std::exp (-1.0 / (0.03 * fs)));
        lineSize = 1; while (lineSize < winLen * 2 + 8) lineSize <<= 1;
        line[0].assign ((size_t) lineSize, 0.0f); line[1].assign ((size_t) lineSize, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (detBuf.begin(), detBuf.end(), 0.0f);
        std::fill (line[0].begin(), line[0].end(), 0.0f); std::fill (line[1].begin(), line[1].end(), 0.0f);
        lp1.reset(); lp2.reset();
        detPos = 0; decimCount = 0; hopCount = 0; writePos = 0;
        phase = 0.0; curSemis = 0.0f; targetSemis = 0.0f; ratio = 1.0; lock = 1.0f;
        lastF0 = 0.0f;
    }

    void setParams (float amountIn, int keyIn) { amount = std::clamp (amountIn, 0.0f, 1.0f); key = keyIn; }
    // transposição fixa em semitons (efeito "voz grave/fina") e modo sempre ligado (latência constante)
    void setShift (float semis) { shift = std::clamp (semis, -12.0f, 12.0f); }
    void setAlwaysOn (bool on)  { alwaysOn = on; }

    bool isActive() const { return amount > 0.001f || std::abs (shift) > 0.01f || alwaysOn; }
    float detectedF0() const { return lastF0; }
    float correctionSemis() const { return curSemis; }

    // processa uma amostra estéreo (ou mono, com ch = 1) no lugar
    void process (float* x, int numChannels)
    {
        // ---- detecção ----
        const float m = numChannels > 1 ? 0.5f * (x[0] + x[1]) : x[0];
        const float f = lp2.process (lp1.process (m, 0), 0);
        if (++decimCount >= decim)
        {
            decimCount = 0;
            detBuf[(size_t) detPos] = f;
            detPos = (detPos + 1) & (detSize - 1);
            if (++hopCount >= hop) { hopCount = 0; analyse(); }
        }

        // suavização da correção por amostra (velocidade de reafinação)
        curSemis += (targetSemis - curSemis) * smoothCoef;
        ratio = std::pow (2.0, curSemis / 12.0);

        // ---- deslocamento de pitch ----
        for (int ch = 0; ch < numChannels; ++ch) line[ch][(size_t) writePos] = x[ch];

        phase += (1.0 - ratio) / winLen;
        phase -= std::floor (phase);
        // sem correção, as duas leituras ficam paradas e somadas fariam um filtro pente: cruza o ganho
        // para uma leitura só (mudar ganho não muda a afinação; mudar o atraso mudaria)
        lock += ((std::abs (ratio - 1.0) < 2.0e-4 ? 1.0f : 0.0f) - lock) * lockCoef;
        const double p2 = phase + 0.5 - std::floor (phase + 0.5);
        float g1 = (float) (0.5 - 0.5 * std::cos (2.0 * pi * phase));
        float g2 = 1.0f - g1;
        const float keep1 = g1 >= g2 ? 1.0f : 0.0f;
        g1 += lock * (keep1 - g1);
        g2 += lock * ((1.0f - keep1) - g2);
        for (int ch = 0; ch < numChannels; ++ch)
            x[ch] = g1 * read (ch, 1.0 + phase * winLen) + g2 * read (ch, 1.0 + p2 * winLen);

        writePos = (writePos + 1) & (lineSize - 1);
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr int detSize = 1024, detWin = 512, hop = 64;

    float read (int ch, double delay) const
    {
        double rp = writePos - delay;
        while (rp < 0) rp += lineSize;
        const int i0 = (int) rp;
        const float fr = (float) (rp - i0);
        const float a = line[ch][(size_t) (i0 & (lineSize - 1))], b = line[ch][(size_t) ((i0 + 1) & (lineSize - 1))];
        return a + fr * (b - a);
    }

    void analyse()
    {
        // janela mais recente em ordem
        float w[detWin];
        double energy = 0;
        for (int i = 0; i < detWin; ++i)
        {
            w[i] = detBuf[(size_t) ((detPos - detWin + i + detSize) & (detSize - 1))];
            energy += (double) w[i] * w[i];
        }
        const double hopSec = hop / dfs;
        const float level = (float) (10.0 * std::log10 (energy / detWin + 1e-12));

        float f0 = 0.0f;
        if (level > -55.0f)
        {
            const int minTau = (int) (dfs / 1000.0), maxTau = std::min (detWin / 2, (int) (dfs / 70.0));
            float d[detWin / 2 + 2];
            double run = 0;
            int found = -1;
            float cmPrev = 1.0f;
            d[0] = 1.0f;
            for (int tau = 1; tau <= maxTau; ++tau)
            {
                double s = 0;
                for (int i = 0; i < detWin - maxTau; ++i) { const float v = w[i] - w[i + tau]; s += v * v; }
                run += s;
                d[tau] = (float) (s * tau / (run + 1e-12));
            }
            for (int tau = minTau; tau < maxTau; ++tau)
                if (d[tau] < 0.15f)
                {
                    while (tau + 1 < maxTau && d[tau + 1] < d[tau]) ++tau;
                    found = tau; break;
                }
            (void) cmPrev;
            if (found > 1)
            {
                const float a = d[found - 1], b = d[found], c = d[found + 1];
                const float denom = a - 2.0f * b + c;
                const float shift = std::abs (denom) > 1e-9f ? 0.5f * (a - c) / denom : 0.0f;
                f0 = (float) (dfs / (found + std::clamp (shift, -1.0f, 1.0f)));
            }
        }
        lastF0 = f0;

        if (f0 > 0.0f && amount > 0.001f)
        {
            const float midi = 69.0f + 12.0f * std::log2 (f0 / 440.0f);
            targetSemis = nearestAllowed (midi) - midi + shift;
            // velocidade: ~400 ms (natural) até ~1 ms (robótico)
            const double tau = 0.4 * std::pow (1.0 - amount, 2.5) + 0.001;
            smoothCoef = (float) (1.0 - std::exp (-1.0 / (tau * fs)));
        }
        else
        {
            targetSemis = shift;                              // sem correção: só a transposição (ou volta ao natural)
            smoothCoef = (float) (1.0 - std::exp (-1.0 / ((std::abs (shift) > 0.01f ? 0.02 : 0.08) * fs)));
        }
        (void) hopSec;
    }

    float nearestAllowed (float midi) const
    {
        if (key <= 0) return std::round (midi);
        static const int major[] = { 0, 2, 4, 5, 7, 9, 11 }, minor[] = { 0, 2, 3, 5, 7, 8, 10 };
        const int root = (key - 1) / 2;
        const int* scale = ((key - 1) % 2 == 0) ? major : minor;
        float best = std::round (midi), bestDist = 1e9f;
        const int base = (int) std::floor (midi) - 2;
        for (int n = base; n <= base + 5; ++n)
        {
            const int pc = ((n - root) % 12 + 12) % 12;
            bool ok = false;
            for (int i = 0; i < 7; ++i) ok |= scale[i] == pc;
            if (ok && std::abs ((float) n - midi) < bestDist) { bestDist = std::abs ((float) n - midi); best = (float) n; }
        }
        return best;
    }

    double fs = 44100, dfs = 11025;
    int decim = 4, decimCount = 0, hopCount = 0, detPos = 0;
    std::vector<float> detBuf;
    Biquad lp1, lp2;

    int winLen = 1764, lineSize = 4096, writePos = 0;
    std::vector<float> line[2];
    double phase = 0.0, ratio = 1.0;
    float curSemis = 0.0f, targetSemis = 0.0f, smoothCoef = 0.001f, lastF0 = 0.0f;
    float lock = 1.0f, lockCoef = 0.001f;

    float amount = 0.0f, shift = 0.0f;
    bool alwaysOn = false;
    int key = 0;
};
