// Análise detalhada: compara "antes" com duas versões processadas (referência e AURA), alinhadas no tempo.
// Uso: LiftDeep <antes> <referencia> <aura> [rotulo]
// Saída: atraso de alinhamento, curva de EQ (função de transferência), curva de nível entrada->saída,
// afinação (desvio em cents da nota mais próxima), ecos, preenchimento das pausas (reverb) e estéreo.
#include "Analysis.h"
#include <cstdio>
#include <map>

namespace
{
    std::vector<float> mono (const juce::AudioBuffer<float>& b)
    {
        std::vector<float> m ((size_t) b.getNumSamples());
        for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
        return m;
    }

    std::vector<float> envDb (const std::vector<float>& x, int hop)
    {
        std::vector<float> e;
        for (size_t s = 0; s + (size_t) hop <= x.size(); s += (size_t) hop)
        {
            double sum = 0;
            for (int i = 0; i < hop; ++i) sum += (double) x[s + (size_t) i] * x[s + (size_t) i];
            e.push_back ((float) (10.0 * std::log10 (sum / hop + 1e-12)));
        }
        return e;
    }

    // atraso (em amostras) de y em relação a x: y[n + lag] ~ x[n]
    int findLag (const std::vector<float>& x, const std::vector<float>& y, double sr)
    {
        const int hop = (int) (sr / 200);  // 5 ms
        auto ex = envDb (x, hop), ey = envDb (y, hop);
        auto clampDb = [] (std::vector<float>& e) { for (auto& v : e) v = std::max (v, -70.0f); };
        clampDb (ex); clampDb (ey);
        const int maxLag = (int) (10.0 * 200);
        int best = 0; double bestC = -1e30;
        for (int lag = -maxLag; lag <= maxLag; ++lag)
        {
            double c = 0, nx = 0, ny = 0;
            for (int i = 0; i < (int) ex.size(); ++i)
            {
                const int j = i + lag;
                if (j < 0 || j >= (int) ey.size()) continue;
                const double a = ex[(size_t) i] + 70, b = ey[(size_t) j] + 70;
                c += a * b; nx += a * a; ny += b * b;
            }
            const double r = c / std::sqrt (nx * ny + 1e-9);
            if (r > bestC) { bestC = r; best = lag; }
        }
        // refino por correlação de forma de onda (±10 ms)
        int coarse = best * hop, fine = coarse; double bestW = -1e30;
        const int start = (int) (sr * 2), len = (int) std::min<size_t> ((size_t) (sr * 8), x.size() - (size_t) start - (size_t) sr);
        for (int d = coarse - hop * 2; d <= coarse + hop * 2; ++d)
        {
            double c = 0;
            for (int i = start; i < start + len; i += 2)
            {
                const int j = i + d;
                if (j < 0 || j >= (int) y.size()) continue;
                c += (double) x[(size_t) i] * y[(size_t) j];
            }
            if (std::abs (c) > bestW) { bestW = std::abs (c); fine = d; }
        }
        return fine;
    }

    // Detector de altura YIN
    float yin (const float* x, int n, double sr, float& aperiodicity)
    {
        const int maxTau = std::min (n / 2, (int) (sr / 70)), minTau = (int) (sr / 900);
        std::vector<float> d ((size_t) maxTau + 1, 0.0f);
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            double s = 0;
            for (int i = 0; i < n - maxTau; ++i) { const float v = x[i] - x[i + tau]; s += v * v; }
            d[(size_t) tau] = (float) s;
        }
        double run = 0;
        std::vector<float> cm ((size_t) maxTau + 1, 1.0f);
        for (int tau = 1; tau <= maxTau; ++tau) { run += d[(size_t) tau]; cm[(size_t) tau] = (float) (d[(size_t) tau] * tau / (run + 1e-12)); }
        int tau = -1;
        for (int t = minTau; t < maxTau; ++t)
            if (cm[(size_t) t] < 0.12f) { while (t + 1 < maxTau && cm[(size_t) t + 1] < cm[(size_t) t]) ++t; tau = t; break; }
        if (tau < 0) { aperiodicity = 1.0f; return 0.0f; }
        aperiodicity = cm[(size_t) tau];
        const float a = cm[(size_t) tau - 1], b = cm[(size_t) tau], c = cm[(size_t) tau + 1];
        const float shift = (a - c) / (2.0f * (a - 2.0f * b + c) + 1e-9f);
        return (float) (sr / (tau + juce::jlimit (-1.0f, 1.0f, shift)));
    }

    struct PitchStats { float meanAbsDev = 0, within10 = 0; int frames = 0; std::vector<float> f0; };

    PitchStats pitchStats (const std::vector<float>& x, double sr, int hop)
    {
        PitchStats p;
        const int n = 2048;
        std::vector<float> dev;
        for (size_t s = 0; s + (size_t) n <= x.size(); s += (size_t) hop)
        {
            double e = 0;
            for (int i = 0; i < n; ++i) e += (double) x[s + (size_t) i] * x[s + (size_t) i];
            float ap = 1, f = 0;
            if (10 * std::log10 (e / n + 1e-12) > -45) f = yin (&x[s], n, sr, ap);
            p.f0.push_back (ap < 0.12f ? f : 0.0f);
            if (f > 0 && ap < 0.12f)
            {
                const float cents = 1200.0f * std::log2 (f / 440.0f);
                float d = std::fmod (cents, 100.0f); if (d < -50) d += 100; if (d >= 50) d -= 100;
                dev.push_back (d);
            }
        }
        p.frames = (int) dev.size();
        for (float d : dev) { p.meanAbsDev += std::abs (d); if (std::abs (d) <= 10) p.within10 += 1; }
        if (! dev.empty()) { p.meanAbsDev /= (float) dev.size(); p.within10 /= (float) dev.size(); }
        return p;
    }

    struct Report
    {
        int lag = 0;
        std::vector<float> h;                 // função de transferência por banda (dB)
        std::map<int, float> levelCurve;      // entrada (dB, bins de 3) -> saída média (dB)
        PitchStats pitch;
        float pitchShiftCents = 0;
        std::vector<std::pair<float, float>> echoes;   // (ms, nível relativo dB)
        float gapFillDb = -100;               // nível nas pausas relativo à voz
        float sideDb = -100;
    };

    Report analyseVersion (const juce::AudioBuffer<float>& before, const juce::AudioBuffer<float>& proc, double sr, const PitchStats& pBefore)
    {
        Report r;
        auto xb = mono (before), xp = mono (proc);
        r.lag = findLag (xb, xp, sr);

        // função de transferência alinhada (só quadros com voz)
        constexpr int order = 12, N = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann, false);
        std::vector<double> pb (N / 2 + 1, 0), pp (N / 2 + 1, 0);
        std::vector<float> fb (2 * N), fp (2 * N);
        auto lvB = envDb (xb, N / 2);
        auto sorted = lvB; std::sort (sorted.begin(), sorted.end());
        const float gate = sorted[sorted.size() / 2] - 12.0f;
        for (size_t s = 0, k = 0; s + N <= xb.size(); s += N / 2, ++k)
        {
            const long j = (long) s + r.lag;
            if (j < 0 || j + N > (long) xp.size()) continue;
            if (k < lvB.size() && lvB[k] < gate) continue;
            std::fill (fb.begin(), fb.end(), 0.0f); std::fill (fp.begin(), fp.end(), 0.0f);
            for (int i = 0; i < N; ++i) { fb[(size_t) i] = xb[s + (size_t) i]; fp[(size_t) i] = xp[(size_t) j + (size_t) i]; }
            win.multiplyWithWindowingTable (fb.data(), N); win.multiplyWithWindowingTable (fp.data(), N);
            fft.performFrequencyOnlyForwardTransform (fb.data()); fft.performFrequencyOnlyForwardTransform (fp.data());
            for (int b = 1; b <= N / 2; ++b) { pb[(size_t) b] += (double) fb[(size_t) b] * fb[(size_t) b]; pp[(size_t) b] += (double) fp[(size_t) b] * fp[(size_t) b]; }
        }
        for (float fc : bandCentres())
        {
            const double lo = fc / std::pow (2.0, 1.0 / 6.0), hi = fc * std::pow (2.0, 1.0 / 6.0);
            double eb = 0, ep = 0;
            for (int b = 1; b <= N / 2; ++b) { const double f = b * sr / N; if (f >= lo && f < hi) { eb += pb[(size_t) b]; ep += pp[(size_t) b]; } }
            r.h.push_back ((float) (10 * std::log10 ((ep + 1e-20) / (eb + 1e-20))));
        }

        // curva entrada -> saída (50 ms)
        const int hop = (int) (0.05 * sr);
        auto eb = envDb (xb, hop);
        std::map<int, std::pair<double, int>> acc;
        for (size_t k = 0; k < eb.size(); ++k)
        {
            const long j = (long) (k * (size_t) hop) + r.lag;
            if (j < 0 || j + hop > (long) xp.size()) continue;
            double e = 0;
            for (int i = 0; i < hop; ++i) e += (double) xp[(size_t) j + (size_t) i] * xp[(size_t) j + (size_t) i];
            const float outDb = (float) (10 * std::log10 (e / hop + 1e-12));
            const int bin = (int) std::floor (eb[k] / 3.0f) * 3;
            if (bin < -66) continue;
            acc[bin].first += outDb; acc[bin].second += 1;
        }
        for (auto& [bin, v] : acc) if (v.second >= 5) r.levelCurve[bin] = (float) (v.first / v.second);

        // afinação
        const int phop = 512;
        r.pitch = pitchStats (xp, sr, phop);
        std::vector<float> diffs;
        const long lagFrames = (long) std::lround ((double) r.lag / phop);
        for (size_t k = 0; k < pBefore.f0.size(); ++k)
        {
            const long j = (long) k + lagFrames;
            if (j < 0 || j >= (long) r.pitch.f0.size()) continue;
            const float a = pBefore.f0[k], b = r.pitch.f0[(size_t) j];
            if (a > 0 && b > 0) { const float d = 1200.0f * std::log2 (b / a); if (std::abs (d) < 400) diffs.push_back (d); }
        }
        if (! diffs.empty()) { std::nth_element (diffs.begin(), diffs.begin() + (long) diffs.size() / 2, diffs.end()); r.pitchShiftCents = diffs[diffs.size() / 2]; }

        // ecos: correlação cruzada entre o "antes" e a saída (banda de voz), procurando cópias atrasadas
        {
            const int ds = 4;   // decimação para acelerar
            std::vector<float> a, b;
            juce::IIRFilter hp, lp;
            for (size_t i = 0; i + ds <= xb.size(); i += ds) a.push_back (xb[i]);
            for (long i = std::max (0L, (long) r.lag); i + ds <= (long) xp.size(); i += ds) b.push_back (xp[(size_t) i]);
            const double dsr = sr / ds;
            const size_t len = std::min (a.size(), b.size());
            const int maxL = (int) (dsr * 1.6);
            std::vector<double> c ((size_t) maxL, 0);
            for (int L = 0; L < maxL; L += 1)
            {
                double s = 0;
                for (size_t i = 0; i + (size_t) L < len; i += 3) s += (double) a[i] * b[i + (size_t) L];
                c[(size_t) L] = std::abs (s);
            }
            const double c0 = *std::max_element (c.begin(), c.begin() + (int) (dsr * 0.01) + 1);
            for (int L = (int) (dsr * 0.06); L < maxL - 1; ++L)
            {
                bool peak = c[(size_t) L] > c[(size_t) L - 1] && c[(size_t) L] >= c[(size_t) L + 1];
                for (int w = -(int) (dsr * 0.03); peak && w <= (int) (dsr * 0.03); ++w)
                    if (L + w >= 0 && L + w < maxL && c[(size_t) (L + w)] > c[(size_t) L]) peak = false;
                const float rel = (float) (20 * std::log10 (c[(size_t) L] / (c0 + 1e-12)));
                if (peak && rel > -24) r.echoes.push_back ({ (float) (L * 1000.0 / dsr), rel });
            }
            std::sort (r.echoes.begin(), r.echoes.end(), [] (auto& p, auto& q) { return p.second > q.second; });
            if (r.echoes.size() > 4) r.echoes.resize (4);
        }

        // preenchimento das pausas (reverb/delay) e estéreo
        {
            auto ep = envDb (xp, hop);
            std::vector<float> speech, gaps;
            const float p50 = sorted[sorted.size() / 2];
            for (size_t k = 0; k < eb.size(); ++k)
            {
                const long j = (long) k + (long) std::lround ((double) r.lag / hop);
                if (j < 0 || j >= (long) ep.size()) continue;
                if (eb[k] > p50 - 6) speech.push_back (ep[(size_t) j]);
                else if (eb[k] < p50 - 30) gaps.push_back (ep[(size_t) j]);
            }
            auto median = [] (std::vector<float> v) { if (v.empty()) return -100.0f; std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
            r.gapFillDb = gaps.size() > 5 ? median (gaps) - median (speech) : -100.0f;
            r.sideDb = analyse (proc, sr).sideRatioDb;
        }
        return r;
    }
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::printf ("uso: LiftDeep <antes> <referencia> <aura> [rotulo]\n"); return 1; }
    juce::AudioBuffer<float> before, ref, ours; double sr = 0, sr2 = 0, sr3 = 0;
    if (! loadAudio (juce::File (juce::String (argv[1])), before, sr) || ! loadAudio (juce::File (juce::String (argv[2])), ref, sr2)
        || ! loadAudio (juce::File (juce::String (argv[3])), ours, sr3)) { std::printf ("falha ao ler\n"); return 1; }

    const auto pb = pitchStats (mono (before), sr, 512);
    const auto rr = analyseVersion (before, ref, sr, pb);
    const auto ra = analyseVersion (before, ours, sr, pb);

    std::printf ("\n######## %s\n", argc > 4 ? argv[4] : "");
    std::printf ("Alinhamento (ms):            LIFT %+8.1f   AURA %+8.1f\n", rr.lag * 1000.0 / sr, ra.lag * 1000.0 / sr);
    std::printf ("Afinacao: desvio medio (c):  antes %5.1f   LIFT %5.1f   AURA %5.1f   (voz natural ~25; autotune < 10)\n", pb.meanAbsDev, rr.pitch.meanAbsDev, ra.pitch.meanAbsDev);
    std::printf ("Afinacao: %% dentro de 10c:   antes %5.0f   LIFT %5.0f   AURA %5.0f\n", pb.within10 * 100, rr.pitch.within10 * 100, ra.pitch.within10 * 100);
    std::printf ("Mudanca de tom (cents):      LIFT %+6.1f   AURA %+6.1f\n", rr.pitchShiftCents, ra.pitchShiftCents);
    std::printf ("Pausas (reverb) vs voz dB:   LIFT %6.1f   AURA %6.1f\n", rr.gapFillDb, ra.gapFillDb);
    std::printf ("Estereo (side/mid dB):       LIFT %6.1f   AURA %6.1f\n", rr.sideDb, ra.sideDb);
    std::printf ("Ecos LIFT:"); for (auto& e : rr.echoes) std::printf ("  %5.0fms %5.1fdB", e.first, e.second); std::printf ("\n");
    std::printf ("Ecos AURA:"); for (auto& e : ra.echoes) std::printf ("  %5.0fms %5.1fdB", e.first, e.second); std::printf ("\n");

    std::printf ("Curva de nivel (entrada -> saida, dB):\n   in    LIFT   AURA\n");
    for (auto& [bin, v] : rr.levelCurve)
    {
        const auto it = ra.levelCurve.find (bin);
        std::printf ("  %4d  %6.1f  %6.1f\n", bin, v, it != ra.levelCurve.end() ? it->second : -99.0f);
    }
    std::printf ("EQ (ganho por banda, dB, relativo a 1 kHz):\n    Hz    LIFT   AURA   dif\n");
    const auto& fc = bandCentres();
    size_t k1 = 0; for (size_t i = 0; i < fc.size(); ++i) if (std::abs (fc[i] - 1000) < std::abs (fc[k1] - 1000)) k1 = i;
    for (size_t i = 0; i < fc.size(); ++i)
    {
        const float a = rr.h[i] - rr.h[k1], b = ra.h[i] - ra.h[k1];
        std::printf ("  %5.0f  %6.1f %6.1f %6.1f\n", fc[i], a, b, b - a);
    }
    std::printf ("Ganho em 1 kHz: LIFT %.1f dB  AURA %.1f dB\n", rr.h[k1], ra.h[k1]);
    return 0;
}
