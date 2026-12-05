// Testa a IA MIX.
//   AssistTest targets <pasta>  -> imprime as curvas-alvo (espectro das vozes finalizadas exN-depois.mp3)
//   AssistTest <pasta>          -> roda o assistente nos exN-antes.mp3 e imprime decisões e valores
#include "Analysis.h"
#include "../Source/VocalAssistant.h"
#include <cstdio>

static std::vector<float> loadMono (const juce::File& f, double& sr)
{
    juce::AudioBuffer<float> b;
    if (! loadAudio (f, b, sr)) return {};
    std::vector<float> m ((size_t) b.getNumSamples());
    for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
    return m;
}

int main (int argc, char** argv)
{
    if (argc < 2) return 1;
    const bool targets = juce::String (argv[1]) == "targets";
    const juce::File dir { juce::String (argv[targets ? 2 : 1]) };

    if (targets)
    {
        std::printf ("    inline constexpr float targets[3][numBands] = {\n");
        for (int i = 1; i <= 3; ++i)
        {
            double sr = 0;
            auto x = loadMono (dir.getChildFile ("ex" + juce::String (i) + "-depois.mp3"), sr);
            auto a = VocalAssistant::analyse (x, sr);
            std::printf ("        { ");
            for (int b = 0; b < VocalAssistant::numBands; ++b) std::printf ("%.1ff%s", a.bandDb[(size_t) b], b + 1 < VocalAssistant::numBands ? ", " : "");
            std::printf (" },\n");
        }
        std::printf ("    };\n");
        return 0;
    }

    const int styleFor[3] = { 0, 1, 2 };
    for (int i = 1; i <= 3; ++i)
    {
        double sr = 0;
        auto x = loadMono (dir.getChildFile ("ex" + juce::String (i) + "-antes.mp3"), sr);
        auto a = VocalAssistant::analyse (x, sr);
        std::printf ("\n===== ex%d  (voz %.1f s, RMS %.1f dB, faixa %.1f dB, ruido %.1f dB, sibil %.1f dB, grave sujo %.1f dB, f0 %.0f Hz, desvio %.0f c, tom %s conf %.2f)\n",
                     i, a.voicedSeconds, a.voicedRmsDb, a.spreadDb, a.noiseGapDb, a.sibilanceDb, a.rumbleDb, a.f0Median, a.tuningDevCents,
                     VocalAssistant::keyName (a.key).toRawUTF8(), a.keyConfidence);
        auto sug = VocalAssistant::suggest (a, styleFor[i - 1], sr);
        for (auto& n : sug.notes) std::printf ("  - %s\n", n.toRawUTF8());
        const auto& s = sug.s;
        std::printf ("FIXO: tune=%.2f clean=%.2f deess=%.2f clarity=%.2f warmth=%.2f presence=%.2f air=%.2f comp=%.2f density=%.2f reverb=%.2f delay=%.2f outputDb=0\n",
                     s.tune, s.clean, s.deess, s.clarity, s.warmth, s.presence, s.air, s.comp, s.density, s.reverb, s.delay);
    }
    return 0;
}
