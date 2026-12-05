#pragma once
// IA MIX: assistente de mixagem vocal.
// 1) analisa a voz (espectro, nível, dinâmica, ruído, sibilância, graves sujos, afinação e tom da música);
// 2) compara com a curva-alvo de "voz de estúdio" do estilo escolhido;
// 3) escolhe os knobs do AURA que levam a voz até o alvo e explica cada decisão.
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <algorithm>
#include <cmath>
#include "Biquad.h"
#include "VocalChain.h"

namespace VocalAssistant
{
    // ---------- bandas de 1/3 de oitava (50 Hz .. 16 kHz) ----------
    inline const std::vector<float>& bands()
    {
        static const std::vector<float> b = [] {
            std::vector<float> v;
            for (float f = 50.0f; f < 17000.0f; f *= std::pow (2.0f, 1.0f / 3.0f)) v.push_back (f);
            return v;
        }();
        return b;
    }
    constexpr int numBands = 26;

    // Curvas-alvo (espectro médio relativo, dB por banda) medidas nas vozes finalizadas das 3 demos
    // de referência (Tests/AssistTest targets). 0 = natural, 1 = brilhante, 2 = encorpada.
    inline constexpr float targets[3][numBands] = {
        { -50.4f, -46.4f, -21.3f, -10.3f, -14.8f, -19.8f, -8.1f, -14.2f, -10.9f, -8.6f, -9.1f, -11.7f, -14.6f, -16.7f, -18.3f, -17.6f, -19.7f, -19.2f, -18.1f, -18.2f, -17.1f, -17.8f, -17.3f, -17.3f, -16.0f, -19.6f },
        { -55.1f, -52.1f, -44.4f, -37.0f, -22.9f, -14.5f, -10.1f, -10.7f, -12.4f, -7.8f, -6.2f, -8.1f, -13.9f, -17.3f, -14.5f, -17.2f, -24.8f, -25.1f, -27.7f, -27.8f, -28.8f, -22.5f, -22.3f, -20.2f, -21.1f, -29.0f },
        { -58.4f, -56.4f, -46.1f, -33.6f, -21.5f, -14.5f, -8.0f, -8.9f, -11.7f, -8.1f, -9.1f, -12.5f, -12.4f, -14.4f, -18.4f, -20.7f, -22.0f, -22.4f, -21.5f, -21.8f, -23.0f, -16.2f, -14.4f, -14.9f, -17.0f, -20.3f },
    };
    constexpr float fitFromHz = 125.0f;   // abaixo disso o espectro reflete a nota fundamental do cantor, não a mixagem

    // suavização leve entre bandas vizinhas (tira os picos dos harmônicos de cada cantor)
    inline std::array<float, numBands> smooth (const float* x)
    {
        std::array<float, numBands> y {};
        for (int b = 0; b < numBands; ++b)
        {
            const float l = x[std::max (0, b - 1)], c = x[b], r = x[std::min (numBands - 1, b + 1)];
            y[(size_t) b] = 0.25f * l + 0.5f * c + 0.25f * r;
        }
        return y;
    }

    struct Analysis
    {
        bool ok = false;
        float voicedSeconds = 0;
        std::array<float, numBands> bandDb {};
        float voicedRmsDb = -100, peakDb = -100, spreadDb = 0, noiseGapDb = 0;
        float sibilanceDb = -100, rumbleDb = -100;
        float f0Median = 0, tuningDevCents = 0;
        int key = 0;             // 0 = não detectado; 1..24 = C maior, C menor, C# maior...
        float keyConfidence = 0;
    };

    // ---------- análise ----------
    inline Analysis analyse (const std::vector<float>& x, double sr)
    {
        Analysis a;
        const int hop = (int) (0.05 * sr);
        if ((int) x.size() < hop * 20) return a;

        std::vector<float> lv;
        float pk = 0;
        for (size_t s = 0; s + (size_t) hop <= x.size(); s += (size_t) hop)
        {
            double e = 0;
            for (int i = 0; i < hop; ++i) { const float v = x[s + (size_t) i]; e += v * v; pk = std::max (pk, std::abs (v)); }
            lv.push_back ((float) (10 * std::log10 (e / hop + 1e-12)));
        }
        auto sorted = lv; std::sort (sorted.begin(), sorted.end());
        auto pct = [&] (float p) { return sorted[(size_t) std::clamp ((int) (p * sorted.size()), 0, (int) sorted.size() - 1)]; };
        const float p10 = pct (0.10f), p50 = pct (0.50f), p95 = pct (0.95f);
        const float gate = p50 - 10.0f;
        a.peakDb = 20 * std::log10 (pk + 1e-9f);
        a.spreadDb = p95 - p50;
        (void) p10;
        const float floorDb = pct (0.03f);              // trechos mais silenciosos = ruído de fundo
        double ve = 0; int vn = 0;
        for (float l : lv) if (l > gate) { ve += std::pow (10.0, l / 10.0); ++vn; }
        a.voicedRmsDb = vn ? (float) (10 * std::log10 (ve / vn)) : -100;
        a.noiseGapDb = a.voicedRmsDb - floorDb;         // relação sinal/ruído
        a.voicedSeconds = vn * 0.05f;
        if (a.voicedSeconds < 2.0f) return a;

        // espectro médio dos trechos com voz
        constexpr int order = 12, N = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann, false);
        std::vector<double> power (N / 2 + 1, 0.0);
        std::vector<float> d (2 * N);
        for (size_t s = 0; s + N <= x.size(); s += N / 2)
        {
            double e = 0; for (int i = 0; i < N; ++i) e += (double) x[s + (size_t) i] * x[s + (size_t) i];
            if (10 * std::log10 (e / N + 1e-12) < gate) continue;
            std::fill (d.begin(), d.end(), 0.0f);
            std::copy (x.begin() + (long) s, x.begin() + (long) s + N, d.begin());
            win.multiplyWithWindowingTable (d.data(), N);
            fft.performFrequencyOnlyForwardTransform (d.data());
            for (int k = 1; k <= N / 2; ++k) power[(size_t) k] += (double) d[(size_t) k] * d[(size_t) k];
        }
        double total = 0, sib = 0, sub = 0, body = 0;
        for (int k = 1; k <= N / 2; ++k)
        {
            const double f = k * sr / N, p = power[(size_t) k];
            total += p;
            if (f >= 5000 && f <= 9000) sib += p;
            if (f >= 40 && f < 80) sub += p;
            if (f >= 150 && f < 400) body += p;
        }
        a.sibilanceDb = (float) (10 * std::log10 ((sib + 1e-20) / (total + 1e-20)));
        a.rumbleDb = (float) (10 * std::log10 ((sub + 1e-20) / (body + 1e-20)));
        const auto& fc = bands();
        for (int b = 0; b < numBands; ++b)
        {
            const double lo = fc[(size_t) b] / std::pow (2.0, 1.0 / 6.0), hi = fc[(size_t) b] * std::pow (2.0, 1.0 / 6.0);
            double e = 0;
            for (int k = 1; k <= N / 2; ++k) { const double f = k * sr / N; if (f >= lo && f < hi) e += power[(size_t) k]; }
            a.bandDb[(size_t) b] = (float) (10 * std::log10 ((e + 1e-20) / (total + 1e-20)));
        }

        // afinação e tom: YIN num sinal reduzido para ~11 kHz
        Biquad lp1, lp2; lp1.set (Biquad::LowPass, sr, 1000, 0.54); lp2.set (Biquad::LowPass, sr, 1000, 1.31);
        const int D = std::max (1, (int) std::lround (sr / 11025.0));
        const double dsr = sr / D;
        std::vector<float> y;
        for (size_t i = 0; i < x.size(); ++i) { const float v = lp2.process (lp1.process (x[i], 0), 0); if (i % (size_t) D == 0) y.push_back (v); }
        const int W = 512, H = 128, maxTau = (int) (dsr / 70), minTau = (int) (dsr / 1000);
        std::vector<float> cm ((size_t) maxTau + 2);
        std::vector<float> f0s, devs;
        std::array<double, 12> pcHist {};
        for (size_t s = 0; s + (size_t) W <= y.size(); s += H)
        {
            double e = 0; for (int i = 0; i < W; ++i) e += (double) y[s + (size_t) i] * y[s + (size_t) i];
            if (10 * std::log10 (e / W + 1e-12) < gate - 6) continue;
            double run = 0;
            for (int tau = 1; tau <= maxTau; ++tau)
            {
                double sum = 0; for (int i = 0; i < W - maxTau; ++i) { const float v = y[s + (size_t) i] - y[s + (size_t) i + (size_t) tau]; sum += v * v; }
                run += sum; cm[(size_t) tau] = (float) (sum * tau / (run + 1e-12));
            }
            int t = -1;
            for (int tau = minTau; tau < maxTau; ++tau) if (cm[(size_t) tau] < 0.12f) { while (tau + 1 < maxTau && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau; t = tau; break; }
            if (t < 2) continue;
            const float p0 = cm[(size_t) t - 1], p1 = cm[(size_t) t], p2 = cm[(size_t) t + 1], den = p0 - 2 * p1 + p2;
            const float f = (float) (dsr / (t + (std::abs (den) > 1e-9f ? std::clamp (0.5f * (p0 - p2) / den, -1.0f, 1.0f) : 0.0f)));
            const float midi = 69 + 12 * std::log2 (f / 440.0f);
            const int note = (int) std::lround (midi);
            f0s.push_back (f);
            devs.push_back (std::abs (midi - (float) note) * 100.0f);
            pcHist[(size_t) (((note % 12) + 12) % 12)] += 1.0;
        }
        if (f0s.size() > 20)
        {
            auto f = f0s; std::nth_element (f.begin(), f.begin() + (long) f.size() / 2, f.end()); a.f0Median = f[f.size() / 2];
            double sdev = 0; for (float v : devs) sdev += v; a.tuningDevCents = (float) (sdev / devs.size());

            // tom: correlação do histograma de notas com os perfis de Krumhansl-Kessler
            static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
            static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
            auto corr = [&] (const double* prof, int root) {
                double mx = 0, my = 0;
                for (int i = 0; i < 12; ++i) { mx += pcHist[(size_t) i]; my += prof[(i - root + 12) % 12]; }
                mx /= 12; my /= 12;
                double sxy = 0, sxx = 0, syy = 0;
                for (int i = 0; i < 12; ++i) { const double dx = pcHist[(size_t) i] - mx, dy = prof[(i - root + 12) % 12] - my; sxy += dx * dy; sxx += dx * dx; syy += dy * dy; }
                return sxy / std::sqrt (sxx * syy + 1e-12);
            };
            double best = -2, second = -2; int bestKey = 0;
            for (int root = 0; root < 12; ++root)
                for (int m = 0; m < 2; ++m)
                {
                    const double r = corr (m == 0 ? maj : mnr, root);
                    if (r > best) { second = best; best = r; bestKey = 1 + root * 2 + m; }
                    else if (r > second) second = r;
                }
            a.keyConfidence = (float) best;
            // tom errado é pior que nenhum: só escolhe com confiança alta e voz suficiente
            a.key = (best > 0.7 && best - second > 0.05 && a.voicedSeconds >= 8.0f) ? bestKey : 0;
        }
        a.ok = true;
        return a;
    }

    // ---------- estilos ----------
    struct Style
    {
        const char* name;
        int target;                 // curva-alvo
        float tune, density, reverb, delay; int delayDiv;
        float cleanBias;
        const char* description;
    };

    inline const std::array<Style, 6>& styles()
    {
        static const std::array<Style, 6> s = {{
            { "Natural (rap / voz falada)", 0, 0.00f, 0.10f, 0.00f, 0.03f, 2, 0.00f, "voz natural, sem afinação, sem efeitos aparentes" },
            { "Trap / Auto-Tune",           1, 0.95f, 0.55f, 0.25f, 0.15f, 1, 0.00f, "autotune forte, voz brilhante, delay de 1/8 e reverb médio" },
            { "Funk",                       2, 0.80f, 0.10f, 0.55f, 0.08f, 2, 0.20f, "autotune, corpo nos graves e bastante ambiência" },
            { "Pop / Melódico",             1, 0.50f, 0.40f, 0.25f, 0.15f, 2, 0.00f, "afinação leve, voz clara e brilhante" },
            { "Sertanejo / Pagode / Gospel",0, 0.30f, 0.35f, 0.30f, 0.12f, 2, 0.00f, "voz quente, afinação suave e reverb de palco" },
            { "Podcast / Fala",             0, 0.00f, 0.20f, 0.00f, 0.00f, 1, 0.25f, "fala limpa e clara, sem efeitos" },
        }};
        return s;
    }

    inline juce::String keyName (int key)
    {
        if (key <= 0) return juce::String::fromUTF8 ("Cromático");
        static const char* n[] = { "Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si" };
        return juce::String::fromUTF8 (n[(key - 1) / 2]) + ((key - 1) % 2 == 0 ? " maior" : " menor");
    }

    // Uma sugestão que o usuário pode marcar/desmarcar antes de aplicar
    struct Item
    {
        juce::String title;                                  // ex.: "Brilho (Air)"
        juce::String value;                                  // ex.: "Air 100%"
        juce::String why;                                    // explicação do produtor
        std::vector<std::pair<juce::String, float>> params;  // ID do parâmetro -> valor
        bool selected = true;
    };

    struct Suggestion
    {
        ChainSettings s;
        juce::StringArray notes;    // observações gerais (estilo, avisos)
        std::vector<Item> items;    // decisões que podem ser aplicadas uma a uma
    };

    // resposta do EQ do AURA (dB) em cada banda para os knobs de tom e o corte de graves do Clean
    inline std::array<float, numBands> eqResponse (const Voicing& v, double fs, float clean, float clarity, float warmth, float presence, float air)
    {
        Biquad hA, hB, cl, wa, pr, ai;
        const double hz = v.hpfMinHz + (v.hpfMaxHz - v.hpfMinHz) * clean;
        hA.set (Biquad::HighPass, fs, hz, 0.54); hB.set (Biquad::HighPass, fs, hz, 1.31);
        cl.set (Biquad::Peak, fs, v.clarityHz, v.clarityQ, v.clarityMaxDb * clarity);
        wa.set (Biquad::LowShelf, fs, v.warmthHz, 0.6, v.warmthMaxDb * warmth);
        pr.set (Biquad::Peak, fs, v.presenceHz, v.presenceQ, v.presenceMaxDb * presence);
        ai.set (Biquad::HighShelf, fs, v.airHz, v.airQ, v.airMaxDb * air);
        std::array<float, numBands> r {};
        const auto& fc = bands();
        for (int b = 0; b < numBands; ++b)
        {
            const double f = fc[(size_t) b];
            r[(size_t) b] = (float) (hA.magnitudeDb (f, fs) + hB.magnitudeDb (f, fs) + cl.magnitudeDb (f, fs)
                                     + wa.magnitudeDb (f, fs) + pr.magnitudeDb (f, fs) + ai.magnitudeDb (f, fs));
        }
        return r;
    }

    inline Suggestion suggest (const Analysis& a, int styleIndex, double fs = 48000.0)
    {
        Suggestion out;
        auto& s = out.s;
        const auto& st = styles()[(size_t) std::clamp (styleIndex, 0, (int) styles().size() - 1)];
        const Voicing v;
        auto pctTxt = [] (float x) { return juce::String (juce::roundToInt (x * 100)) + "%"; };
        auto& n = out.notes;
        enum { kInput, kClean, kWarmth, kClarity, kPresence, kAir, kDeess, kComp, kTune, kSpace, kCount };
        std::vector<juce::StringArray> why (kCount);
        auto say = [&why] (int k, const juce::String& text) { why[(size_t) k].add (text); };

        s.magic = 0.8f;      // com MAGIC 8 os knobs valem exatamente o valor escolhido
        s.mix = 1.0f; s.outputDb = 0.0f;
        n.add (juce::String::fromUTF8 ("Estilo escolhido: ") + juce::String::fromUTF8 (st.name) + " — " + juce::String::fromUTF8 (st.description) + ".");

        // entrada
        s.inputDb = std::clamp (-20.0f - a.voicedRmsDb, -12.0f, 12.0f);
        if (std::abs (s.inputDb) >= 1.0f)
            say (kInput, juce::String::fromUTF8 ("Sua voz chegou com média de ") + juce::String (a.voicedRmsDb, 1) + " dB: ajustei a entrada em "
                   + (s.inputDb > 0 ? "+" : "") + juce::String (s.inputDb, 1) + " dB.");
        if (a.peakDb > -1.0f)
            n.add (juce::String::fromUTF8 ("Atenção: a gravação chegou a ") + juce::String (a.peakDb, 1) + juce::String::fromUTF8 (" dB de pico; pode ter estourado (clip). Grave um pouco mais baixo."));

        // limpeza: ruído entre frases e grave sujo
        float clean = 0.25f;
        if (a.noiseGapDb < 30) clean = 0.70f; else if (a.noiseGapDb < 45) clean = 0.45f;
        const bool rumble = a.rumbleDb > -20.0f;
        if (rumble) clean = std::max (clean, 0.75f);
        clean = std::min (1.0f, clean + st.cleanBias);
        // regra de produtor: o corte de graves nunca passa de ~60% da nota da voz (não come a fundamental)
        bool cappedByVoice = false;
        if (a.f0Median > 0)
        {
            const float maxHpf = 0.6f * a.f0Median;
            const float cap = std::clamp ((maxHpf - v.hpfMinHz) / (v.hpfMaxHz - v.hpfMinHz), 0.1f, 1.0f);
            if (clean > cap) { clean = cap; cappedByVoice = true; }
        }
        s.clean = clean;
        if (a.noiseGapDb < 45)
            say (kClean, juce::String::fromUTF8 ("O ruído de fundo está só ") + juce::String (juce::roundToInt (a.noiseGapDb)) + juce::String::fromUTF8 (" dB abaixo da voz: vale limpar as pausas."));
        else
            say (kClean, juce::String::fromUTF8 ("Gravação sem ruído de fundo (") + juce::String (juce::roundToInt (a.noiseGapDb)) + juce::String::fromUTF8 (" dB abaixo da voz)."));
        if (rumble)
            say (kClean, juce::String::fromUTF8 ("Tem grave sujo/vento abaixo de 80 Hz: vale subir o corte de graves."));
        if (cappedByVoice)
            say (kClean, juce::String::fromUTF8 ("Para não tirar o peso da sua voz (nota média ") + juce::String (juce::roundToInt (a.f0Median))
                 + juce::String::fromUTF8 (" Hz), o corte de graves fica no máximo em ") + juce::String (juce::roundToInt (v.hpfMinHz + (v.hpfMaxHz - v.hpfMinHz) * clean)) + " Hz.");
        if (! rumble && a.noiseGapDb >= 45)
            say (kClean, juce::String::fromUTF8 ("Só uma limpeza leve."));

        // tom: busca dos knobs que aproximam o espectro da curva-alvo
        const auto tgt = smooth (targets[st.target]);
        const auto in = smooth (a.bandDb.data());
        float p[4] = { 0.2f, 0.3f, 0.2f, 0.6f };   // clarity, warmth, presence, air
        auto cost = [&] (const float* q) {
            const auto eq = eqResponse (v, fs, clean, q[0], q[1], q[2], q[3]);
            const auto& fc = bands();
            float d[numBands]; float mean = 0; int cnt = 0;
            for (int b = 0; b < numBands; ++b) { if (fc[(size_t) b] < fitFromHz) continue; d[b] = in[(size_t) b] + eq[(size_t) b] - tgt[(size_t) b]; mean += d[b]; ++cnt; }
            mean /= (float) cnt;
            float c = 0;
            for (int b = 0; b < numBands; ++b) if (fc[(size_t) b] >= fitFromHz) c += (d[b] - mean) * (d[b] - mean);
            return c;
        };
        for (int iter = 0; iter < 6; ++iter)
            for (int k = 0; k < 4; ++k)
            {
                float bestV = p[k], bestC = cost (p);
                for (int step = 0; step <= 20; ++step)
                {
                    p[k] = step * 0.05f;
                    const float c = cost (p);
                    if (c < bestC - 1e-4f) { bestC = c; bestV = p[k]; }
                }
                p[k] = bestV;
            }
        s.clarity = p[0]; s.warmth = p[1]; s.presence = p[2]; s.air = p[3];

        // explicações do tom: compara regiões da voz com o alvo
        auto region = [&] (float lo, float hi, const auto& arr) {
            float sum = 0; int c = 0; const auto& fc = bands();
            for (int b = 0; b < numBands; ++b) if (fc[(size_t) b] >= lo && fc[(size_t) b] < hi) { sum += arr[(size_t) b]; ++c; }
            return c ? sum / c : 0.0f; };
        auto rel = [&] (float lo, float hi) {
            std::array<float, numBands> diff {};
            for (int b = 0; b < numBands; ++b) diff[(size_t) b] = in[(size_t) b] - tgt[(size_t) b];
            return region (lo, hi, diff) - region (300, 3000, diff); };
        const float body = rel (100, 300), mud = rel (1500, 3500), pres = rel (5000, 8000), airR = rel (8000, 17000);
        if (body < -2)  say (kWarmth, juce::String::fromUTF8 ("A voz está fina (falta corpo nos graves): Warmth em ") + pctTxt (s.warmth) + ".");
        else if (body > 2) say (kWarmth, juce::String::fromUTF8 ("A voz já tem bastante grave: Warmth contido em ") + pctTxt (s.warmth) + ".");
        if (mud > 2)    say (kClarity, juce::String::fromUTF8 ("Os médios-agudos estão ásperos/anasalados: Clarity em ") + pctTxt (s.clarity) + juce::String::fromUTF8 (" para suavizar."));
        if (pres < -2)  say (kPresence, juce::String::fromUTF8 ("Falta presença (a voz fica atrás da batida): Presence em ") + pctTxt (s.presence) + ".");
        if (airR < -3)  say (kAir, juce::String::fromUTF8 ("Falta brilho e \"ar\" nos agudos: Air em ") + pctTxt (s.air) + juce::String::fromUTF8 (" para o som de estúdio."));
        else if (airR > 3) say (kAir, juce::String::fromUTF8 ("Os agudos já estão brilhantes: Air moderado em ") + pctTxt (s.air) + ".");

        // sibilância prevista depois do EQ
        {
            const auto eq = eqResponse (v, fs, clean, s.clarity, s.warmth, s.presence, s.air);
            float sibBoost = 0; int c = 0; const auto& fc = bands();
            for (int b = 0; b < numBands; ++b) if (fc[(size_t) b] >= 5000 && fc[(size_t) b] <= 9000) { sibBoost += eq[(size_t) b]; ++c; }
            sibBoost /= std::max (1, c);
            const float predicted = a.sibilanceDb + sibBoost;
            s.deess = std::clamp (0.15f + (predicted + 16.0f) * 0.07f, 0.1f, 0.9f);
            if (s.deess > 0.5f)
                say (kDeess, juce::String::fromUTF8 ("Os \"S\" e \"CH\" ficariam agressivos com o brilho: De-Ess em ") + pctTxt (s.deess) + ".");
        }

        // dinâmica
        s.comp = std::clamp (0.80f + (a.spreadDb - 5.0f) * 0.05f, 0.80f, 1.0f);
        say (kComp, juce::String::fromUTF8 ("O volume da voz varia ") + juce::String (a.spreadDb, 1) + juce::String::fromUTF8 (" dB entre as partes fortes e médias: compressão em ")
               + pctTxt (s.comp) + juce::String::fromUTF8 (" (mais o nivelador automático) para ficar constante como em estúdio."));

        // estilo: afinação, densidade e espaço
        s.density = st.density; s.reverb = st.reverb; s.delay = st.delay; s.delayDiv = st.delayDiv;
        s.tune = st.tune; s.tuneKey = 0;
        if (st.tune > 0)
        {
            if (a.key > 0)
            {
                s.tuneKey = a.key;
                say (kTune, juce::String::fromUTF8 ("Tom detectado na sua voz: ") + keyName (a.key) + juce::String::fromUTF8 (" (confiança ") + juce::String (juce::roundToInt (a.keyConfidence * 100))
                       + juce::String::fromUTF8 ("%). A afinação vai puxar para as notas desse tom. Se a música for em outro tom, troque no seletor do TUNE."));
            }
            else
                say (kTune, juce::String::fromUTF8 ("Não deu para identificar o tom com segurança: afinação no modo Cromático (funciona em qualquer música)."));
            say (kTune, juce::String::fromUTF8 ("Sua afinação natural desvia em média ") + juce::String (juce::roundToInt (a.tuningDevCents)) + juce::String::fromUTF8 (" cents da nota: TUNE em ") + pctTxt (s.tune) + ".");
        }
        else if (a.tuningDevCents > 0)
            say (kTune, juce::String::fromUTF8 ("Estilo sem afinação automática (TUNE desligado)."));

        static const char* divNames[] = { "1/4", "1/8", "1/8 D", "1/16" };
        say (kSpace, juce::String::fromUTF8 ("Estilo ") + juce::String::fromUTF8 (st.name) + ": " + juce::String::fromUTF8 (st.description) + ".");

        // ---------- itens marcáveis ----------
        auto u8 = [] (const char* t) { return juce::String::fromUTF8 (t); };
        auto add = [&] (int k, const char* title, const juce::String& value, std::vector<std::pair<juce::String, float>> params)
        {
            Item it;
            it.title = u8 (title); it.value = value; it.params = std::move (params);
            it.why = why[(size_t) k].joinIntoString (" ");
            if (it.why.isEmpty()) it.why = u8 ("Ajuste para chegar no som do estilo escolhido.");
            out.items.push_back (std::move (it));
        };
        add (kInput,    "Entrada",            (s.inputDb > 0 ? "+" : "") + juce::String (s.inputDb, 1) + " dB", { { "input", s.inputDb } });
        add (kClean,    "Limpeza (Clean)",    "Clean " + pctTxt (s.clean),       { { "clean", s.clean } });
        add (kWarmth,   "Corpo (Warmth)",     "Warmth " + pctTxt (s.warmth),     { { "warmth", s.warmth } });
        add (kClarity,  "Clareza (Clarity)",  "Clarity " + pctTxt (s.clarity),   { { "clarity", s.clarity } });
        add (kPresence, "Presença (Presence)", "Presence " + pctTxt (s.presence), { { "presence", s.presence } });
        add (kAir,      "Brilho (Air)",       "Air " + pctTxt (s.air),           { { "air", s.air } });
        add (kDeess,    "De-Ess",             "De-Ess " + pctTxt (s.deess),      { { "deess", s.deess } });
        add (kComp,     "Compressão",         "Comp " + pctTxt (s.comp),         { { "comp", s.comp } });
        add (kTune,     "Afinação (TUNE)",    "TUNE " + pctTxt (s.tune) + (s.tune > 0 ? juce::String::fromUTF8 (" · ") + keyName (s.tuneKey) : juce::String()),
             { { "tune", s.tune }, { "tuneKey", (float) s.tuneKey } });
        add (kSpace,    "Espaço e densidade", juce::String ("Density ") + pctTxt (s.density) + juce::String::fromUTF8 (" · Reverb ") + pctTxt (s.reverb) + juce::String::fromUTF8 (" · Delay ") + pctTxt (s.delay) + " (" + divNames[s.delayDiv] + ")",
             { { "density", s.density }, { "reverb", s.reverb }, { "delay", s.delay }, { "delayDiv", (float) s.delayDiv } });
        return out;
    }
}
