// Compara pares antes/depois: LiftAnalyze <pasta>  (espera exN-antes.mp3 / exN-depois.mp3)
#include "Analysis.h"
#include <cstdio>

int main (int argc, char** argv)
{
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::String ("."));

    std::vector<std::vector<float>> diffs;
    for (int ex = 1; ex <= 3; ++ex)
    {
        juce::AudioBuffer<float> a, b; double srA = 0, srB = 0;
        if (! loadAudio (dir.getChildFile ("ex" + juce::String (ex) + "-antes.mp3"), a, srA)
            || ! loadAudio (dir.getChildFile ("ex" + juce::String (ex) + "-depois.mp3"), b, srB))
        { std::printf ("falha ao ler ex%d\n", ex); return 1; }

        const auto fa = analyse (a, srA), fb = analyse (b, srB);
        std::printf ("\n=== ex%d  (%.1f s @ %.0f Hz / %.1f s @ %.0f Hz)\n", ex,
                     a.getNumSamples() / srA, srA, b.getNumSamples() / srB, srB);
        std::printf ("               antes    depois\n");
        std::printf ("RMS dB       %7.1f  %7.1f\n", fa.rmsDb, fb.rmsDb);
        std::printf ("Pico dB      %7.1f  %7.1f\n", fa.peakDb, fb.peakDb);
        std::printf ("Crest dB     %7.1f  %7.1f\n", fa.crestDb, fb.crestDb);
        std::printf ("Nivel P95    %7.1f  %7.1f\n", fa.loudP95, fb.loudP95);
        std::printf ("Nivel P50    %7.1f  %7.1f\n", fa.loudP50, fb.loudP50);
        std::printf ("Nivel P10    %7.1f  %7.1f   (ruido/pausas)\n", fa.loudP10, fb.loudP10);
        std::printf ("Faixa P95-P50%7.1f  %7.1f\n", fa.loudP95 - fa.loudP50, fb.loudP95 - fb.loudP50);
        std::printf ("Side/Mid dB  %7.1f  %7.1f   (largura: reverb/delay)\n", fa.sideRatioDb, fb.sideRatioDb);
        std::printf ("Sibil. dB    %7.1f  %7.1f\n", fa.sibilanceDb, fb.sibilanceDb);

        std::vector<float> d;
        for (size_t i = 0; i < fa.bandDb.size(); ++i) d.push_back (fb.bandDb[i] - fa.bandDb[i]);
        diffs.push_back (d);
    }

    std::printf ("\nDiferenca de espectro (depois - antes, dB, tonal relativo)\n  Hz      ex1    ex2    ex3   media\n");
    const auto& fc = bandCentres();
    for (size_t i = 0; i < fc.size(); ++i)
    {
        const float m = (diffs[0][i] + diffs[1][i] + diffs[2][i]) / 3.0f;
        std::printf ("%6.0f  %6.1f %6.1f %6.1f  %6.1f\n", fc[i], diffs[0][i], diffs[1][i], diffs[2][i], m);
    }
    return 0;
}
