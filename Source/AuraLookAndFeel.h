#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace AuraColours
{
    inline const juce::Colour gold      { 0xffd4ac5e };
    inline const juce::Colour goldDark  { 0xff8a6a2c };
    inline const juce::Colour text      { 0xffe8e4dc };
    inline const juce::Colour textDim   { 0xff8b8780 };
    inline const juce::Colour panel     { 0xff121214 };
    inline const juce::Colour panelEdge { 0xff2c2b2e };
    inline const juce::Colour face      { 0xff1c1c1f };
}

class AuraLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AuraLookAndFeel()
    {
        using namespace AuraColours;
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff0b0b0c));
        setColour (juce::ComboBox::outlineColourId, panelEdge);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, gold);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff141416));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, goldDark);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff0b0b0c));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, goldDark);
        setColour (juce::ScrollBar::thumbColourId, goldDark);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0b0b0c));
        setColour (juce::TextButton::textColourOffId, textDim);
        setColour (juce::TextButton::textColourOnId, text);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return juce::Font (juce::FontOptions (14.0f).withStyle ("Bold"));
    }

    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);

        juce::Path arrow;
        const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centred);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0xff0b0b0c));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (over || down ? AuraColours::goldDark : AuraColours::panelEdge);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        if (slider.getProperties().getWithDefault ("magic", false))
            drawMagicKnob (g, x, y, w, h, pos, startAngle, endAngle);
        else
            drawSmallKnob (g, x, y, w, h, pos, startAngle, endAngle, slider.isMouseOverOrDragging());
    }

private:
    static void drawSmallKnob (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float a0, float a1, bool hot)
    {
        using namespace AuraColours;
        const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f;
        const auto c = bounds.getCentre();
        const float angle = a0 + pos * (a1 - a0);

        // trilha + arco de valor
        juce::Path track;
        track.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0xff2a292c));
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path arc;
        arc.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, angle, true);
        g.setColour (hot ? gold.brighter (0.2f) : gold);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // sombra
        const float capR = radius * 0.76f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (c.x - capR, c.y - capR + 3.0f, capR * 2, capR * 2);

        // corpo serrilhado
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff47464b), c.x, c.y - capR,
                                                 juce::Colour (0xff111113), c.x, c.y + capR, false));
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2, capR * 2);

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        for (int i = 0; i < 36; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 36.0f;
            const auto p1 = c.getPointOnCircumference (capR * 0.86f, a);
            const auto p2 = c.getPointOnCircumference (capR, a);
            g.drawLine ({ p1, p2 }, 1.0f);
        }

        // topo
        const float topR = capR * 0.72f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35343a), c.x, c.y - topR,
                                                 juce::Colour (0xff18181a), c.x, c.y + topR, false));
        g.fillEllipse (c.x - topR, c.y - topR, topR * 2, topR * 2);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawEllipse (c.x - topR, c.y - topR, topR * 2, topR * 2, 1.0f);

        // ponteiro
        g.setColour (text);
        g.drawLine ({ c.getPointOnCircumference (topR * 0.25f, angle), c.getPointOnCircumference (capR * 0.92f, angle) }, 2.2f);
    }

    static void drawMagicKnob (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1)
    {
        using namespace AuraColours;
        const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float R = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 24.0f;
        const auto c = bounds.getCentre();
        const float angle = a0 + pos * (a1 - a0);

        // escala 0..10
        g.setFont (juce::Font (juce::FontOptions (11.0f).withStyle ("Bold")));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / 10.0f;
            const bool lit = (float) i / 10.0f <= pos + 0.001f;
            g.setColour (lit ? gold : textDim.withAlpha (0.6f));
            g.drawLine ({ c.getPointOnCircumference (R + 5.0f, a), c.getPointOnCircumference (R + 11.0f, a) }, 1.6f);
            const auto tp = c.getPointOnCircumference (R + 20.0f, a);
            g.drawText (juce::String (i), juce::Rectangle<float> (18, 14).withCentre (tp), juce::Justification::centred);
        }

        // brilho do arco
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, R + 1.5f, R + 1.5f, 0.0f, a0, angle, true);
        g.setColour (gold.withAlpha (0.25f));
        g.strokePath (arc, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (gold);
        g.strokePath (arc, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // sombra e aro metálico
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (c.x - R, c.y - R + 6.0f, R * 2, R * 2);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5960), c.x, c.y - R,
                                                 juce::Colour (0xff0d0d0f), c.x, c.y + R, false));
        g.fillEllipse (c.x - R, c.y - R, R * 2, R * 2);

        // tampa dourada
        const float r = R * 0.84f;
        juce::ColourGradient goldGrad (juce::Colour (0xfff8e2a2), c.x - r * 0.35f, c.y - r * 0.45f,
                                       juce::Colour (0xff5e4416), c.x + r * 0.6f, c.y + r * 0.9f, true);
        goldGrad.addColour (0.45, juce::Colour (0xffc79d4c));
        g.setGradientFill (goldGrad);
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);

        // anéis concêntricos (metal escovado)
        for (float rr = r * 0.12f; rr < r; rr += 2.0f)
        {
            g.setColour ((int) rr % 4 == 0 ? juce::Colours::white.withAlpha (0.05f)
                                           : juce::Colours::black.withAlpha (0.05f));
            g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 1.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 1.5f);

        // ponteiro
        g.setColour (juce::Colour (0xff2a1d08));
        g.drawLine ({ c.getPointOnCircumference (r * 0.42f, angle), c.getPointOnCircumference (r * 0.9f, angle) }, 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawLine ({ c.getPointOnCircumference (r * 0.42f, angle + 0.02f), c.getPointOnCircumference (r * 0.9f, angle + 0.02f) }, 1.0f);
    }
};
