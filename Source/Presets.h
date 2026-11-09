#pragma once

// Presets de fábrica. O "Padrão" é o resultado da calibração (Tests/LiftMatch.cpp);
// os demais são variações dele por estilo. Com MAGIC = 8 os knobs valem exatamente o que está aqui.
// Ordem: magic, clean, deess, clarity, warmth, presence, air, comp, density, reverb, delay, delayDiv
struct FactoryPreset
{
    const char* name;
    float magic, clean, deess, clarity, warmth, presence, air, comp, density, reverb, delay;
    int delayDiv;   // 0 = 1/4, 1 = 1/8, 2 = 1/8 pontuada, 3 = 1/16
};

inline constexpr FactoryPreset factoryPresets[] =
{
    { "Padrão",              0.80f, 0.30f, 0.70f, 0.10f, 0.30f, 0.00f, 0.80f, 1.00f, 0.60f, 0.10f, 0.45f, 2 },
    { "Trap - Lead",         0.85f, 0.35f, 0.75f, 0.20f, 0.20f, 0.30f, 0.95f, 1.00f, 0.70f, 0.10f, 0.40f, 1 },
    { "Trap - Melódico",     0.80f, 0.30f, 0.70f, 0.15f, 0.30f, 0.20f, 0.90f, 0.90f, 0.55f, 0.40f, 0.55f, 2 },
    { "Trap - Adlibs",       0.90f, 0.45f, 0.65f, 0.30f, 0.10f, 0.40f, 0.80f, 1.00f, 0.80f, 0.30f, 0.70f, 3 },
    { "Drill",               0.85f, 0.40f, 0.70f, 0.30f, 0.15f, 0.35f, 0.75f, 1.00f, 0.75f, 0.10f, 0.35f, 3 },
    { "Funk - Lead",         0.90f, 0.35f, 0.65f, 0.20f, 0.35f, 0.45f, 0.70f, 1.00f, 0.80f, 0.05f, 0.20f, 1 },
    { "Funk - Montagem",     0.95f, 0.45f, 0.60f, 0.35f, 0.25f, 0.55f, 0.60f, 1.00f, 0.95f, 0.00f, 0.15f, 3 },
    { "Rap - Boom Bap",      0.80f, 0.30f, 0.60f, 0.15f, 0.50f, 0.20f, 0.60f, 0.90f, 0.70f, 0.10f, 0.15f, 1 },
    { "Rap - Seco",          0.80f, 0.35f, 0.65f, 0.20f, 0.35f, 0.25f, 0.70f, 0.95f, 0.60f, 0.00f, 0.00f, 1 },
    { "Sertanejo",           0.80f, 0.25f, 0.65f, 0.05f, 0.45f, 0.10f, 0.80f, 0.85f, 0.45f, 0.40f, 0.35f, 2 },
    { "Piseiro / Forró",     0.85f, 0.30f, 0.65f, 0.15f, 0.35f, 0.30f, 0.80f, 0.95f, 0.60f, 0.25f, 0.30f, 1 },
    { "Pagode",              0.75f, 0.25f, 0.60f, 0.05f, 0.50f, 0.10f, 0.75f, 0.80f, 0.45f, 0.35f, 0.25f, 2 },
    { "Gospel",              0.80f, 0.25f, 0.65f, 0.05f, 0.40f, 0.10f, 0.90f, 0.80f, 0.40f, 0.55f, 0.35f, 0 },
    { "MPB / Acústico",      0.65f, 0.20f, 0.55f, 0.00f, 0.50f, 0.05f, 0.70f, 0.65f, 0.30f, 0.40f, 0.15f, 0 },
    { "Pop - Brilhante",     0.85f, 0.30f, 0.75f, 0.15f, 0.25f, 0.25f, 1.00f, 0.95f, 0.55f, 0.30f, 0.40f, 2 },
    { "R&B - Suave",         0.75f, 0.25f, 0.65f, 0.05f, 0.55f, 0.05f, 0.85f, 0.85f, 0.45f, 0.50f, 0.40f, 2 },
    { "Rock",                0.85f, 0.30f, 0.55f, 0.30f, 0.35f, 0.45f, 0.65f, 1.00f, 0.90f, 0.25f, 0.20f, 1 },
    { "Reggaeton",           0.85f, 0.35f, 0.70f, 0.20f, 0.25f, 0.30f, 0.85f, 1.00f, 0.65f, 0.25f, 0.40f, 2 },
    { "Lo-fi",               0.75f, 0.20f, 0.40f, 0.00f, 0.70f, 0.00f, 0.10f, 0.85f, 0.90f, 0.30f, 0.25f, 0 },
    { "Podcast / Fala",      0.80f, 0.65f, 0.60f, 0.20f, 0.45f, 0.20f, 0.55f, 0.95f, 0.40f, 0.00f, 0.00f, 1 },
    { "Live / Stream",       0.75f, 0.70f, 0.60f, 0.15f, 0.40f, 0.20f, 0.60f, 0.90f, 0.45f, 0.05f, 0.00f, 1 },
    { "Coral / Backing",     0.70f, 0.30f, 0.75f, 0.10f, 0.25f, 0.00f, 0.85f, 0.80f, 0.35f, 0.65f, 0.25f, 0 },
};

inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));
