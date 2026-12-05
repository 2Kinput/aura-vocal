#include "PluginEditor.h"

namespace
{
    juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
    juce::Font font (float size, bool bold = false)
    {
        auto o = juce::FontOptions (size);
        return juce::Font (bold ? o.withStyle ("Bold") : o);
    }
    constexpr int editorW = 1060, editorH = 600;
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const char* paramId, const juce::String& name,
            const juce::String& tooltip, bool isMagic)
    : magic (isMagic)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (magic ? 320 : 200);
    slider.getProperties().set ("magic", magic);
    slider.setTooltip (tooltip);
    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);

    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));

    nameLabel.setText (name, juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setFont (font (magic ? 18.0f : 12.5f, true));
    nameLabel.setColour (juce::Label::textColourId, magic ? AuraColours::gold : AuraColours::text);
    nameLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (nameLabel);

    valueLabel.setJustificationType (juce::Justification::centred);
    valueLabel.setFont (font (11.0f));
    valueLabel.setColour (juce::Label::textColourId, AuraColours::textDim);
    valueLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (valueLabel);

    auto update = [this] { valueLabel.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); };
    slider.onValueChange = update;
    update();
}

void Knob::resized()
{
    auto r = getLocalBounds();
    auto value = r.removeFromBottom (14);
    auto name  = r.removeFromBottom (magic ? 24 : 17);
    valueLabel.setBounds (value);
    nameLabel.setBounds (name);
    const int side = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (side, side));
}

//==============================================================================
void VuMeter::setValue (float grDb)
{
    // balística de VU (~300 ms)
    const float target = toPos (grDb);
    value += (target - value) * (target > value ? 0.35f : 0.12f);
    repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();

    // moldura
    g.setColour (juce::Colour (0xff070708));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (juce::Colour (0xff3a383c));
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);

    // mostrador iluminado
    auto face = b.reduced (10.0f);
    juce::ColourGradient lamp (juce::Colour (0xfff6e7bb), face.getCentreX(), face.getY() + face.getHeight() * 0.35f,
                               juce::Colour (0xffb3954f), face.getX(), face.getBottom(), true);
    g.setGradientFill (lamp);
    g.fillRoundedRectangle (face, 4.0f);

    const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.18f);
    const float radius = face.getHeight() * 0.86f;
    const float aMin = juce::degreesToRadians (-48.0f), aMax = juce::degreesToRadians (48.0f);
    auto angleFor = [&] (float pos) { return aMin + pos * (aMax - aMin); };

    // arco da escala, zona vermelha acima de 10 dB
    juce::Path scale, red;
    scale.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, aMin, angleFor (toPos (10.0f)), true);
    red.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (toPos (10.0f)), aMax, true);
    g.setColour (juce::Colour (0xff2b2418));
    g.strokePath (scale, juce::PathStrokeType (1.5f));
    g.setColour (juce::Colour (0xffb8342a));
    g.strokePath (red, juce::PathStrokeType (4.0f));

    g.setFont (font (11.0f, true));
    for (float db : { 0.0f, 1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 10.0f, 15.0f, 20.0f })
    {
        const float a = angleFor (toPos (db));
        g.setColour (db >= 10.0f ? juce::Colour (0xffa32b22) : juce::Colour (0xff2b2418));
        g.drawLine ({ pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + 7.0f, a) }, 1.5f);
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (24, 14).withCentre (pivot.getPointOnCircumference (radius + 17.0f, a)),
                    juce::Justification::centred);
    }

    g.setColour (juce::Colour (0xff3a3020));
    g.setFont (font (12.0f, true));
    g.drawText ("GR  dB", face.withTrimmedTop (face.getHeight() * 0.48f).removeFromTop (18), juce::Justification::centred);
    g.setFont (font (10.0f));
    g.drawText ("AURA", face.withTrimmedTop (face.getHeight() * 0.62f).removeFromTop (14), juce::Justification::centred);

    // ponteiro (recortado dentro do mostrador)
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (face.toNearestInt());
    const float a = angleFor (value);
    g.setColour (juce::Colours::black.withAlpha (0.15f));
    g.drawLine ({ pivot.translated (3, 2), pivot.getPointOnCircumference (radius + 4.0f, a).translated (3, 2) }, 2.0f);
    g.setColour (juce::Colour (0xff17130d));
    g.drawLine ({ pivot, pivot.getPointOnCircumference (radius + 4.0f, a) }, 1.6f);

    // vidro
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.18f), face.getX(), face.getY(),
                                             juce::Colours::transparentWhite, face.getX(), face.getCentreY(), false));
    g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.5f), 4.0f);

    // tampa do pivô
    g.setColour (juce::Colour (0xff070708));
    g.fillRect (face.withTop (face.getBottom() - 6.0f));
}

//==============================================================================
void LevelMeter::setLevel (float linear)
{
    level = juce::jmax (linear, level * 0.86f);
    if (level >= peakHold) { peakHold = level; holdFrames = 30; }
    else if (--holdFrames < 0) peakHold *= 0.95f;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto label = b.removeFromBottom (18.0f);

    g.setColour (AuraColours::textDim);
    g.setFont (font (11.0f, true));
    g.drawText (name, label, juce::Justification::centred);

    g.setColour (juce::Colour (0xff070708));
    g.fillRoundedRectangle (b, 4.0f);

    auto inner = b.reduced (5.0f);
    constexpr int segments = 26;
    const float segH = inner.getHeight() / (float) segments;
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    const float peakDb = juce::Decibels::gainToDecibels (peakHold, -60.0f);

    for (int i = 0; i < segments; ++i)
    {
        const float segDb = -48.0f + 48.0f * (float) (i + 1) / (float) segments;
        const auto colour = segDb > -3.0f ? juce::Colour (0xffe0453a)
                          : segDb > -12.0f ? juce::Colour (0xffe6b84c)
                                           : juce::Colour (0xff7cc96f);
        const bool lit = db >= segDb - 48.0f / (float) segments;
        const bool isPeak = std::abs (peakDb - segDb) < 48.0f / (float) segments && peakDb > -47.0f;
        auto seg = juce::Rectangle<float> (inner.getX(), inner.getBottom() - segH * (float) (i + 1), inner.getWidth(), segH - 1.5f);
        g.setColour (lit || isPeak ? colour : colour.withAlpha (0.10f));
        g.fillRect (seg);
    }
}

//==============================================================================
AuraVocalEditor::AuraVocalEditor (AuraVocalProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      magic    (p.apvts, ParamIDs::magic,    "MAGIC",    u8 ("Um knob faz tudo: gira limpeza, tom, compressão e ambiência juntos. 0 = voz crua, 10 = tratamento completo."), true),
      input    (p.apvts, ParamIDs::input,    "INPUT",    u8 ("Ganho de entrada. Ajuste até o medidor IN ficar no amarelo nos trechos mais fortes.")),
      output   (p.apvts, ParamIDs::output,   "OUTPUT",   u8 ("Volume final do plugin.")),
      tune     (p.apvts, ParamIDs::tune,     "TUNE",     u8 ("Afinação automática: puxa a voz para a nota certa. Pouco = natural, muito = efeito robótico do trap.")),
      clean    (p.apvts, ParamIDs::clean,    "CLEAN",    u8 ("Corta graves sujos e reduz o ruído do ambiente entre as frases.")),
      deess    (p.apvts, ParamIDs::deess,    "DE-ESS",   u8 ("Suaviza o \"sss\" e o \"ch\" agressivos.")),
      clarity  (p.apvts, ParamIDs::clarity,  "CLARITY",  u8 ("Tira o som abafado (embolado) e deixa a voz mais nítida.")),
      warmth   (p.apvts, ParamIDs::warmth,   "WARMTH",   u8 ("Dá corpo e calor nos graves da voz.")),
      presence (p.apvts, ParamIDs::presence, "PRESENCE", u8 ("Traz a voz pra frente da mix.")),
      air      (p.apvts, ParamIDs::air,      "AIR",      u8 ("Brilho e ar nos agudos, som de estúdio caro.")),
      comp     (p.apvts, ParamIDs::comp,     "COMP",     u8 ("Compressão: deixa o volume da voz mais constante.")),
      density  (p.apvts, ParamIDs::density,  "DENSITY",  u8 ("Saturação suave: voz mais encorpada e densa.")),
      reverb   (p.apvts, ParamIDs::reverb,   "REVERB",   u8 ("Ambiência (reverb) sem embolar a voz.")),
      delay    (p.apvts, ParamIDs::delay,    "DELAY",    u8 ("Ecos ping-pong sincronizados ao BPM do projeto.")),
      mix      (p.apvts, ParamIDs::mix,      "MIX",      u8 ("Mistura entre a voz original e a tratada."))
{
    setLookAndFeel (&lnf);

    for (auto* k : { &magic, &input, &output, &tune, &clean, &deess, &clarity, &warmth, &presence, &air,
                     &comp, &density, &reverb, &delay, &mix })
        addAndMakeVisible (*k);

    // presets
    refreshPresetBox();
    presetBox.setTooltip ("Presets por estilo musical");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx >= 0 && idx != proc.getCurrentProgram())
            proc.setCurrentProgram (idx);
    };
    addAndMakeVisible (presetBox);

    auto step = [this] (int dir)
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + dir + n) % n);
        presetBox.setSelectedItemIndex (proc.getCurrentProgram(), juce::dontSendNotification);
    };
    prevPreset.onClick = [step] { step (-1); };
    nextPreset.onClick = [step] { step (1); };
    addAndMakeVisible (prevPreset);
    addAndMakeVisible (nextPreset);

    // tempo do delay
    delayDivBox.addItemList (juce::StringArray { "1/4", "1/8", "1/8 D", "1/16" }, 1);
    delayDivBox.setTooltip ("Tempo do delay em relação ao BPM");
    delayDivAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ParamIDs::delayDiv, delayDivBox);
    addAndMakeVisible (delayDivBox);

    // tom da afinação
    tuneKeyBox.addItemList (tuneKeyNames(), 1);
    tuneKeyBox.setTooltip (u8 ("Tom da música. Cromático funciona em qualquer música; escolher o tom deixa a afinação mais musical."));
    tuneKeyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ParamIDs::tuneKey, tuneKeyBox);
    addAndMakeVisible (tuneKeyBox);

    // bypass
    bypassButton.setClickingTogglesState (true);
    bypassButton.setTooltip ("Liga/desliga todo o processamento para comparar antes e depois");
    bypassButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xffe0453a));
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::bypass, bypassButton);
    addAndMakeVisible (bypassButton);

    // IA MIX
    aiButton.setTooltip (u8 ("IA MIX: a IA escuta a sua voz e ajusta todos os knobs como um produtor."));
    aiButton.setColour (juce::TextButton::textColourOffId, AuraColours::gold);
    aiButton.onClick = [this] { textPanel.setVisible (false); aiPanel.setVisible (true); aiPanel.toFront (true); };
    addAndMakeVisible (aiButton);

    // comando de texto / efeitos por trecho
    textButton.setTooltip (u8 ("Escreva o que quer: \"adicione um delay\", \"voz de rádio\"... para um trecho marcado ou para a voz inteira."));
    textButton.setColour (juce::TextButton::textColourOffId, AuraColours::gold);
    textButton.onClick = [this] { aiPanel.setVisible (false); textPanel.setVisible (true); textPanel.toFront (true); };
    addAndMakeVisible (textButton);

    vu.setTooltip (u8 ("Mostra o quanto o AURA está trabalhando (redução de ganho)."));
    addAndMakeVisible (vu);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);

    // painel da IA por cima de tudo (adicionado por último)
    aiPanel.setComponentID ("aiPanel");
    addChildComponent (aiPanel);
    textPanel.setComponentID ("textPanel");
    addChildComponent (textPanel);

    setSize (editorW, editorH);
    startTimerHz (30);
}

AuraVocalEditor::~AuraVocalEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AuraVocalEditor::refreshPresetBox()
{
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedItemIndex (proc.getCurrentProgram(), juce::dontSendNotification);
}

void AuraVocalEditor::timerCallback()
{
    vu.setValue (proc.chain.reductionDb.load());
    inMeter.setLevel (proc.chain.inputPeak.load());
    outMeter.setLevel (proc.chain.outputPeak.load());

    if (presetBox.getSelectedItemIndex() != proc.getCurrentProgram())
        presetBox.setSelectedItemIndex (proc.getCurrentProgram(), juce::dontSendNotification);
}

void AuraVocalEditor::drawSection (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    const auto rf = r.toFloat();
    g.setColour (AuraColours::panel.withAlpha (0.92f));
    g.fillRoundedRectangle (rf, 8.0f);
    g.setColour (AuraColours::panelEdge);
    g.drawRoundedRectangle (rf.reduced (0.5f), 8.0f, 1.0f);

    auto titleArea = r.removeFromTop (30).toFloat();
    g.setColour (AuraColours::gold);
    g.setFont (font (12.0f, true));
    g.drawText (title, titleArea, juce::Justification::centred);
    g.setColour (AuraColours::panelEdge);
    g.drawLine (rf.getX() + 14.0f, titleArea.getBottom(), rf.getRight() - 14.0f, titleArea.getBottom(), 1.0f);
}

void AuraVocalEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (background, 0, 0);

    // cabeçalho
    g.setColour (AuraColours::gold);
    g.setFont (font (28.0f, true));
    g.drawText ("AURA", 30, 12, 110, 36, juce::Justification::centredLeft);
    g.setColour (AuraColours::textDim);
    g.setFont (font (10.5f, true));
    g.drawText ("VOCAL PROCESSOR", 120, 24, 140, 14, juce::Justification::centredLeft);

    // painel principal
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (mainPanel.toFloat(), 10.0f);
    g.setColour (AuraColours::panelEdge);
    g.drawRoundedRectangle (mainPanel.toFloat().reduced (0.5f), 10.0f, 1.0f);

    drawSection (g, secTune,    "TUNE");
    drawSection (g, secClean,   "CLEAN");
    drawSection (g, secTone,    "TONE");
    drawSection (g, secControl, "CONTROL");
    drawSection (g, secSpace,   "SPACE");
    drawSection (g, secMaster,  "MASTER");

    // fluxo do sinal
    g.setColour (AuraColours::textDim.withAlpha (0.8f));
    g.setFont (font (11.0f, true));
    g.drawText (u8 ("ENTRADA  →  CLEAN  →  TUNE  →  TONE  →  CONTROL  →  SPACE  →  MASTER  →  SAÍDA"),
                0, getHeight() - 34, getWidth(), 20, juce::Justification::centred);
}

void AuraVocalEditor::resized()
{
    // fundo de metal escovado (gerado uma vez)
    background = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true);
    {
        juce::Graphics g (background);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff222225), 0, 0,
                                                 juce::Colour (0xff0d0d0f), 0, (float) getHeight(), false));
        g.fillAll();

        juce::Random rng (1234);
        for (int y = 0; y < getHeight(); ++y)
        {
            const float a = rng.nextFloat() * 0.045f;
            g.setColour (rng.nextBool() ? juce::Colours::white.withAlpha (a) : juce::Colours::black.withAlpha (a * 1.5f));
            g.drawHorizontalLine (y, 0.0f, (float) getWidth());
        }

        // parafusos
        for (auto p : { juce::Point<float> (12, 12), juce::Point<float> ((float) getWidth() - 12, 12),
                        juce::Point<float> (12, (float) getHeight() - 12), juce::Point<float> ((float) getWidth() - 12, (float) getHeight() - 12) })
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6a70), p.x - 4, p.y - 4,
                                                     juce::Colour (0xff1a1a1c), p.x + 4, p.y + 4, false));
            g.fillEllipse (p.x - 5, p.y - 5, 10, 10);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawLine (p.x - 3.5f, p.y + 3.5f, p.x + 3.5f, p.y - 3.5f, 1.2f);
        }

        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRect (getLocalBounds(), 1);
    }

    // cabeçalho
    presetBox.setBounds (getWidth() / 2 - 150, 16, 300, 30);
    prevPreset.setBounds (presetBox.getX() - 36, 16, 30, 30);
    nextPreset.setBounds (presetBox.getRight() + 6, 16, 30, 30);
    bypassButton.setBounds (getWidth() - 30 - 100, 16, 100, 30);
    aiButton.setBounds (bypassButton.getX() - 10 - 110, 16, 110, 30);
    textButton.setBounds (aiButton.getX() - 8 - 84, 16, 84, 30);
    aiPanel.setBounds (getLocalBounds());
    textPanel.setBounds (getLocalBounds());

    // painel principal
    mainPanel = { 24, 64, getWidth() - 48, 256 };
    vu.setBounds (mainPanel.getX() + 18, mainPanel.getY() + 22, 300, 212);
    magic.setBounds (mainPanel.getCentreX() - 125, mainPanel.getY() + 2, 250, 252);

    const int rightX = mainPanel.getRight() - 18;
    outMeter.setBounds (rightX - 30, mainPanel.getY() + 22, 30, 212);
    output.setBounds (outMeter.getX() - 92, mainPanel.getY() + 70, 84, 110);
    input.setBounds (output.getX() - 88, mainPanel.getY() + 70, 84, 110);
    inMeter.setBounds (input.getX() - 38, mainPanel.getY() + 22, 30, 212);

    // seções
    const int top = mainPanel.getBottom() + 14, height = 196, gap = 12;
    const float unit = (float) (getWidth() - 48 - gap * 5) / 12.4f;
    int x = 24;
    auto take = [&] (float units)
    {
        juce::Rectangle<int> r (x, top, juce::roundToInt (unit * units), height);
        x = r.getRight() + gap;
        return r;
    };
    secClean   = take (2.0f);
    secTune    = take (1.4f);
    secTone    = take (4.0f);
    secControl = take (2.0f);
    secSpace   = take (2.0f);
    secMaster  = { x, top, getWidth() - 24 - x, height };

    auto layoutKnobs = [] (juce::Rectangle<int> sec, std::initializer_list<Knob*> knobs)
    {
        auto area = sec.withTrimmedTop (40).withHeight (112);
        const int w = area.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            k->setBounds (area.removeFromLeft (w).reduced (4, 0));
    };

    layoutKnobs (secTune,    { &tune });
    tuneKeyBox.setBounds (secTune.getCentreX() - 50, secTune.getBottom() - 38, 100, 24);
    layoutKnobs (secClean,   { &clean, &deess });
    layoutKnobs (secTone,    { &clarity, &warmth, &presence, &air });
    layoutKnobs (secControl, { &comp, &density });
    layoutKnobs (secSpace,   { &reverb, &delay });
    layoutKnobs (secMaster,  { &mix });

    delayDivBox.setBounds (delay.getBounds().getCentreX() - 38, secSpace.getBottom() - 38, 76, 24);
}
