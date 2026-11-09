#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Ícone do AURA Vocal: microfone dourado sobre placa escura.
inline void drawAuraMicIcon (juce::Graphics& g, float size)
{
    const float s = size;
    const auto gold1 = juce::Colour (0xfff8e2a2), gold2 = juce::Colour (0xffc79d4c), gold3 = juce::Colour (0xff6e5019);

    // placa
    juce::Rectangle<float> plate (s * 0.04f, s * 0.04f, s * 0.92f, s * 0.92f);
    const float corner = s * 0.22f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2e), 0, plate.getY(),
                                             juce::Colour (0xff0a0a0b), 0, plate.getBottom(), false));
    g.fillRoundedRectangle (plate, corner);
    g.setColour (gold2.withAlpha (0.85f));
    g.drawRoundedRectangle (plate.reduced (s * 0.012f), corner, juce::jmax (1.0f, s * 0.018f));

    auto goldFill = [&] (float x0, float y0, float x1, float y1)
    {
        juce::ColourGradient grad (gold1, x0, y0, gold3, x1, y1, false);
        grad.addColour (0.45, gold2);
        g.setGradientFill (grad);
    };

    const float cx = s * 0.5f;

    // cápsula
    juce::Rectangle<float> capsule (cx - s * 0.135f, s * 0.17f, s * 0.27f, s * 0.42f);
    goldFill (capsule.getX(), capsule.getY(), capsule.getRight(), capsule.getBottom());
    g.fillRoundedRectangle (capsule, s * 0.135f);

    // grade
    if (s >= 32.0f)
    {
        g.setColour (juce::Colour (0xff3a2a0c).withAlpha (0.55f));
        const float th = juce::jmax (1.0f, s * 0.012f);
        for (int i = 1; i <= 4; ++i)
        {
            const float y = capsule.getY() + capsule.getHeight() * 0.12f * (float) i + s * 0.02f;
            g.fillRect (capsule.getX() + s * 0.04f, y, capsule.getWidth() - s * 0.08f, th);
        }
    }
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillRoundedRectangle (capsule.getX() + s * 0.04f, capsule.getY() + s * 0.05f, s * 0.035f, capsule.getHeight() * 0.45f, s * 0.02f);

    // suporte em U
    const float strokeW = s * 0.05f;
    juce::Path holder;
    const float r = s * 0.2f, arcY = s * 0.42f;
    holder.addCentredArc (cx, arcY, r, r, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi * 3.0f, true);
    goldFill (cx - r, arcY, cx + r, arcY + r);
    g.strokePath (holder, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // haste e base
    g.fillRoundedRectangle (cx - strokeW * 0.5f, arcY + r, strokeW, s * 0.14f, strokeW * 0.3f);
    g.fillRoundedRectangle (cx - s * 0.15f, arcY + r + s * 0.12f, s * 0.3f, strokeW, strokeW * 0.5f);
}
