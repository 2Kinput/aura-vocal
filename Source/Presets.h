#pragma once

// Presets de fábrica. "Padrão", "Rap - Natural", "Trap - Auto-Tune" e "Funk - Auto-Tune" saíram da
// calibração contra as 3 demos de referência (Tests/LiftMatch.cpp); os demais são variações por estilo.
// Com MAGIC = 8 os knobs valem exatamente o que está aqui.
// Ordem: magic, clean, deess, clarity, warmth, presence, air, comp, density, reverb, delay, delayDiv, tune
struct FactoryPreset
{
    const char* name;
    float magic, clean, deess, clarity, warmth, presence, air, comp, density, reverb, delay;
    int delayDiv;   // 0 = 1/4, 1 = 1/8, 2 = 1/8 pontuada, 3 = 1/16
    float tune = 0.0f;   // afinação automática (0 = desligada)
};

inline constexpr FactoryPreset factoryPresets[] =
{
    { "Padrão",              0.80f, 0.35f, 0.20f, 0.80f, 0.13f, 0.55f, 1.00f, 0.88f, 0.58f, 0.28f, 0.00f, 2, 0.95f },
    { "Rap - Natural",       0.80f, 0.25f, 0.28f, 0.40f, 0.13f, 0.00f, 0.13f, 0.98f, 0.00f, 0.00f, 0.03f, 2, 0.00f },
    { "Trap - Auto-Tune",    0.80f, 0.35f, 0.20f, 0.80f, 0.13f, 0.55f, 1.00f, 0.88f, 0.58f, 0.28f, 0.20f, 1, 0.95f },
    { "Funk - Auto-Tune",    0.80f, 0.75f, 0.00f, 0.00f, 0.58f, 0.30f, 1.00f, 1.00f, 0.08f, 0.60f, 0.08f, 2, 0.80f },
    { "Trap - Lead",         0.85f, 0.35f, 0.75f, 0.20f, 0.20f, 0.30f, 0.95f, 1.00f, 0.70f, 0.05f, 0.16f, 1, 0.85f },
    { "Trap - Melódico",     0.80f, 0.30f, 0.70f, 0.15f, 0.30f, 0.20f, 0.90f, 0.90f, 0.55f, 0.18f, 0.22f, 2, 0.70f },
    { "Trap - Adlibs",       0.90f, 0.45f, 0.65f, 0.30f, 0.10f, 0.40f, 0.80f, 1.00f, 0.80f, 0.14f, 0.28f, 3, 1.00f },
    { "Drill",               0.85f, 0.40f, 0.70f, 0.30f, 0.15f, 0.35f, 0.75f, 1.00f, 0.75f, 0.05f, 0.14f, 3, 0.60f },
    { "Funk - Lead",         0.90f, 0.35f, 0.65f, 0.20f, 0.35f, 0.45f, 0.70f, 1.00f, 0.80f, 0.02f, 0.08f, 1, 0.80f },
    { "Funk - Montagem",     0.95f, 0.45f, 0.60f, 0.35f, 0.25f, 0.55f, 0.60f, 1.00f, 0.95f, 0.00f, 0.06f, 3, 0.90f },
    { "Rap - Boom Bap",      0.80f, 0.30f, 0.60f, 0.15f, 0.50f, 0.20f, 0.60f, 0.90f, 0.70f, 0.05f, 0.06f, 1, 0.00f },
    { "Rap - Seco",          0.80f, 0.35f, 0.65f, 0.20f, 0.35f, 0.25f, 0.70f, 0.95f, 0.60f, 0.00f, 0.00f, 1, 0.00f },
    { "Sertanejo",           0.80f, 0.25f, 0.65f, 0.05f, 0.45f, 0.10f, 0.80f, 0.85f, 0.45f, 0.18f, 0.14f, 2, 0.35f },
    { "Piseiro / Forró",     0.85f, 0.30f, 0.65f, 0.15f, 0.35f, 0.30f, 0.80f, 0.95f, 0.60f, 0.11f, 0.12f, 1, 0.55f },
    { "Pagode",              0.75f, 0.25f, 0.60f, 0.05f, 0.50f, 0.10f, 0.75f, 0.80f, 0.45f, 0.16f, 0.10f, 2, 0.30f },
    { "Gospel",              0.80f, 0.25f, 0.65f, 0.05f, 0.40f, 0.10f, 0.90f, 0.80f, 0.40f, 0.25f, 0.14f, 0, 0.30f },
    { "MPB / Acústico",      0.65f, 0.20f, 0.55f, 0.00f, 0.50f, 0.05f, 0.70f, 0.65f, 0.30f, 0.18f, 0.06f, 0, 0.10f },
    { "Pop - Brilhante",     0.85f, 0.30f, 0.75f, 0.15f, 0.25f, 0.25f, 1.00f, 0.95f, 0.55f, 0.14f, 0.16f, 2, 0.50f },
    { "R&B - Suave",         0.75f, 0.25f, 0.65f, 0.05f, 0.55f, 0.05f, 0.85f, 0.85f, 0.45f, 0.22f, 0.16f, 2, 0.45f },
    { "Rock",                0.85f, 0.30f, 0.55f, 0.30f, 0.35f, 0.45f, 0.65f, 1.00f, 0.90f, 0.11f, 0.08f, 1, 0.00f },
    { "Reggaeton",           0.85f, 0.35f, 0.70f, 0.20f, 0.25f, 0.30f, 0.85f, 1.00f, 0.65f, 0.11f, 0.16f, 2, 0.75f },
    { "Lo-fi",               0.75f, 0.20f, 0.40f, 0.00f, 0.70f, 0.00f, 0.10f, 0.85f, 0.90f, 0.14f, 0.10f, 0, 0.20f },
    { "Podcast / Fala",      0.80f, 0.65f, 0.60f, 0.20f, 0.45f, 0.20f, 0.55f, 0.95f, 0.40f, 0.00f, 0.00f, 1, 0.00f },
    { "Live / Stream",       0.75f, 0.70f, 0.60f, 0.15f, 0.40f, 0.20f, 0.60f, 0.90f, 0.45f, 0.02f, 0.00f, 1, 0.20f },
    { "Coral / Backing",     0.70f, 0.30f, 0.75f, 0.10f, 0.25f, 0.00f, 0.85f, 0.80f, 0.35f, 0.29f, 0.10f, 0, 0.30f },
};

inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

// Preset calibrado para cada uma das 3 demos de referência (usado por Tests/LiftMatch eval)
inline constexpr int demoPresetIndex[3] = { 1, 0, 3 };
