#pragma once
// Interpreta comandos de texto em português ("adicione um delay", "voz de rádio de 0:10 até 0:15", "mais brilho").
#include <juce_core/juce_core.h>
#include "RegionFx.h"

namespace CommandParser
{
    struct Result
    {
        bool understood = false;
        bool needsRegion = false;       // pediu efeito de trecho, mas não há trecho selecionado
        bool hasTime = false;           // o texto trouxe os tempos
        bool wholeTrack = false;        // "na música toda"
        double t0 = 0, t1 = 0;
        bool regionMode = false;        // o comando vale para um trecho
        bool clear = false;             // remover efeitos do trecho
        RegionEffect fx;
        std::vector<std::pair<juce::String, float>> deltas;   // ajustes da voz inteira: parâmetro -> variação
        std::vector<std::pair<juce::String, float>> sets;     // ajustes da voz inteira: parâmetro -> valor
        juce::StringArray said;         // o que foi entendido (para a resposta)
    };

    inline juce::String normalise (juce::String t)
    {
        t = t.toLowerCase();
        const char* from[] = { "á","à","ã","â","ä","é","ê","è","í","ì","ó","ô","õ","ò","ú","ù","ü","ç" };
        const char* to[]   = { "a","a","a","a","a","e","e","e","i","i","o","o","o","o","u","u","u","c" };
        for (int i = 0; i < 18; ++i) t = t.replace (juce::String::fromUTF8 (from[i]), to[i]);
        return " " + t.replaceCharacters (",;!?()\"", "       ") + " ";
    }

    inline bool has (const juce::String& t, std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (t.contains (w)) return true;
        return false;
    }

    inline juce::String fmtTime (double s)
    {
        const int m = (int) (s / 60);
        return juce::String (m) + ":" + juce::String (s - m * 60.0, 1).paddedLeft ('0', 4);
    }

    // extrai até dois tempos: "1:05", "0:10.5", "12s", "12 segundos", "dos 10 aos 15 segundos"
    inline std::vector<double> findTimes (const juce::String& t)
    {
        std::vector<double> times;
        const juce::String s = t.replaceCharacter (',', '.');
        int i = 0;
        const int n = s.length();
        std::vector<std::pair<double, bool>> nums;   // valor, já está em mm:ss
        while (i < n)
        {
            if (juce::CharacterFunctions::isDigit (s[i]))
            {
                int j = i;
                while (j < n && (juce::CharacterFunctions::isDigit (s[j]) || s[j] == '.')) ++j;
                double v = s.substring (i, j).getDoubleValue();
                bool clock = false;
                if (j < n && s[j] == ':' && j + 1 < n && juce::CharacterFunctions::isDigit (s[j + 1]))
                {
                    int k = j + 1;
                    while (k < n && (juce::CharacterFunctions::isDigit (s[k]) || s[k] == '.')) ++k;
                    v = v * 60.0 + s.substring (j + 1, k).getDoubleValue();
                    clock = true; j = k;
                }
                // ignora números que fazem parte de "1/8", "1/4" e de "semitons"
                const juce::String after = s.substring (j, j + 10).trimStart();
                const bool fraction = (j < n && s[j] == '/') || (i > 0 && s[i - 1] == '/');
                const bool semis = after.startsWith ("semit") || after.startsWith ("tom");
                if (! fraction && ! semis) nums.push_back ({ v, clock || after.startsWith ("s") || after.startsWith ("seg") });
                i = j;
            }
            else ++i;
        }
        const bool mentionsSeconds = s.contains ("segundo") || s.contains ("seg ");
        for (auto& [v, ok] : nums)
            if (ok || mentionsSeconds) times.push_back (v);
        if (times.size() > 2) times.resize (2);
        return times;
    }

    inline Result parse (const juce::String& text, bool hasSelection)
    {
        Result r;
        const auto t = normalise (text);

        // tempos no texto
        auto times = findTimes (t);
        if (times.size() == 2) { r.hasTime = true; r.t0 = std::min (times[0], times[1]); r.t1 = std::max (times[0], times[1]); }
        else if (times.size() == 1) { r.hasTime = true; r.t0 = times[0]; r.t1 = times[0] + 4.0; }   // um tempo só: 4 s a partir dele
        r.wholeTrack = has (t, { "musica toda", "musica inteira", "faixa toda", "faixa inteira", "o tempo todo", "tudo" });

        const bool more = has (t, { "mais", "aument", "sobe", "suba", "coloc", "adicion", "bota", "poe", "quero", "add" });
        const bool less = has (t, { "menos", "diminu", "abaix", "reduz", "tira", "tire", "remov", "sem " });
        const float scale = has (t, { "muito", "bastante", "forte", "bem " }) ? 2.0f : has (t, { "pouco", "leve", "levemente", "sutil" }) ? 0.5f : 1.0f;

        // efeitos que só fazem sentido num trecho
        const bool wRadio = has (t, { "radio", "am ", "antig" });
        const bool wPhone = has (t, { "telefon", "celular", "ligacao", "megafon", "walkie" });
        const bool wRobot = has (t, { "robo", "robot", "autotune", "auto-tune", "auto tune", "t-pain", "tpain" });
        const bool wEcho  = has (t, { "delay", " eco ", " ecos ", " eco,", " echo ", "repeti" });   // " eco " com espaços: "trecho" contém "echo"
        const bool wRev   = has (t, { "reverb", "reverber", "igreja", "hall", "catedral", "ambiencia", "espaco" });
        float pitch = 0;
        if (has (t, { "oitava abaixo", "oitava pra baixo", "oitava para baixo" })) pitch = -12;
        else if (has (t, { "oitava acima", "oitava pra cima", "oitava para cima" })) pitch = 12;
        else if (has (t, { "monstro", "demoni", "diabo" })) pitch = -7;
        else if (has (t, { "esquilo", "chipmunk", "crianca", "desenho" })) pitch = 7;
        else if (has (t, { "voz grave", "voz grossa", "grosso", "mais grave" }) && (hasSelection || r.hasTime || r.wholeTrack)) pitch = -4;
        else if (has (t, { "voz fina", "fininha", "voz aguda", "mais fina" }) && (hasSelection || r.hasTime || r.wholeTrack)) pitch = 4;
        {   // "+3 semitons", "-2 semitom"
            const int p = t.indexOf ("semit");
            if (p > 0)
            {
                auto before = t.substring (juce::jmax (0, p - 6), p).trim();
                auto num = before.fromLastOccurrenceOf (" ", false, false).trim();
                if (num.isEmpty()) num = before;
                if (num.containsAnyOf ("0123456789")) pitch = juce::jlimit (-12.0f, 12.0f, num.retainCharacters ("-+0123456789").getFloatValue());
                if (less && pitch > 0) pitch = -pitch;
            }
        }

        const bool regionWords = wRadio || wPhone || wRobot || std::abs (pitch) > 0.01f;
        r.regionMode = hasSelection || r.hasTime || r.wholeTrack || has (t, { "trecho", "corte", "parte", "selecion", "pedaco" });

        if (r.regionMode && has (t, { "remov", "tira", "tire", "apaga", "limpa", "sem efeito", "desfaz" }) && ! regionWords && ! wEcho && ! wRev)
        {
            r.clear = true; r.understood = true;
            r.said.add (juce::String::fromUTF8 ("removi os efeitos do trecho"));
            return r;
        }

        if (r.regionMode && (regionWords || wEcho || wRev))
        {
            auto& fx = r.fx;
            if (wRadio) { fx.radio = true; r.said.add (juce::String::fromUTF8 ("voz de rádio")); }
            if (wPhone) { fx.phone = true; r.said.add (juce::String::fromUTF8 ("voz de telefone")); }
            if (wRobot) { fx.robot = true; r.said.add (juce::String::fromUTF8 ("voz robótica (autotune no máximo)")); }
            if (std::abs (pitch) > 0.01f)
            {
                fx.pitch = pitch;
                r.said.add (juce::String::fromUTF8 (pitch < 0 ? "voz mais grave (" : "voz mais fina (") + (pitch > 0 ? "+" : "") + juce::String ((int) pitch) + " semitons)");
            }
            if (wEcho)
            {
                fx.echo = juce::jlimit (0.2f, 1.0f, 0.6f * scale);
                fx.echoDiv = has (t, { "curto", "rapido", "slap" }) ? 1 : has (t, { "longo", "lento" }) ? 3 : has (t, { "pontuad", "1/8 d", "1/8d" }) ? 2 : t.contains ("1/8") ? 1 : 0;
                static const char* divs[] = { "1/4", "1/8", "1/8 pontuado", "1/2" };
                r.said.add (juce::String::fromUTF8 ("eco/delay de ") + divs[fx.echoDiv] + (scale > 1 ? " forte" : scale < 1 ? " leve" : ""));
            }
            if (wRev)
            {
                fx.reverb = juce::jlimit (0.2f, 1.0f, 0.6f * scale);
                r.said.add (juce::String::fromUTF8 ("reverb") + (scale > 1 ? " grande" : scale < 1 ? " leve" : ""));
            }
            r.understood = true;
            return r;
        }

        if (regionWords)   // ex.: "voz de rádio" sem trecho
        {
            r.understood = true; r.needsRegion = true;
            return r;
        }

        // ---------- ajustes da voz inteira ----------
        const float step = 0.15f * scale;
        auto delta = [&] (const char* id, float sign, const char* what)
        { r.deltas.push_back ({ id, sign * step }); r.said.add (juce::String::fromUTF8 (what)); };
        const float dir = less ? -1.0f : 1.0f;
        if (has (t, { "brilh", "agud", " ar ", "aberta", "clara" }))       delta ("air", dir, less ? "menos brilho" : "mais brilho");
        if (has (t, { "grave", "corpo", "peso", "encorpad", "gorda" }))   delta ("warmth", dir, less ? "menos grave/corpo" : "mais corpo nos graves");
        if (has (t, { "presenc", "frente", "na cara", "destac" }))        delta ("presence", dir, less ? "menos presença" : "mais presença");
        if (has (t, { " s ", "sibil", "chiad", "esse", "sss" }))         { r.deltas.push_back ({ "deess", (less ? 1.0f : -1.0f) * step }); r.said.add (juce::String::fromUTF8 (less ? "menos \"S\" (mais De-Ess)" : "mais \"S\" (menos De-Ess)")); }
        if (has (t, { "abafad", "embolad", "nasal", "anasalad" }))       { r.deltas.push_back ({ "clarity", step }); r.said.add (juce::String::fromUTF8 ("menos som abafado/anasalado (mais Clarity)")); }
        if (has (t, { "seca", "seco", "sem reverb", "sem efeito" }))     { r.sets.push_back ({ "reverb", 0.0f }); r.sets.push_back ({ "delay", 0.0f }); r.said.add (juce::String::fromUTF8 ("voz seca (sem reverb e delay)")); }
        else
        {
            if (wRev)  delta ("reverb", dir, less ? "menos reverb/espaço" : "mais reverb/espaço");
            if (wEcho) delta ("delay", dir, less ? "menos delay" : "mais delay");
        }
        if (has (t, { "afinad", "afinacao" }))                            delta ("tune", dir, less ? "menos afinação automática" : "mais afinação automática");
        if (has (t, { "natural" }) && ! more)                             { r.sets.push_back ({ "tune", 0.0f }); r.said.add (juce::String::fromUTF8 ("afinação desligada (voz natural)")); }
        if (has (t, { "comprim", "constante", "compress", "control" }))   delta ("comp", dir, less ? "menos compressão" : "mais compressão");
        if (has (t, { "satur", "sujo", "suja", "quente", "densa", "grunge", "distorc" })) delta ("density", dir, less ? "menos saturação" : "mais saturação/densidade");
        if (has (t, { "ruido", "barulho", "chiado de fundo", "limp" }))   delta ("clean", 1.0f, "mais limpeza de ruído");
        if (has (t, { "volume", "mais alto", "mais alta", "mais baixo", "mais baixa" }))
        {
            const bool down = has (t, { "baix", "menos" });
            r.deltas.push_back ({ "output", (down ? -2.0f : 2.0f) * scale });
            r.said.add (juce::String::fromUTF8 (down ? "volume mais baixo" : "volume mais alto"));
        }
        r.understood = ! r.said.isEmpty();
        return r;
    }
}
