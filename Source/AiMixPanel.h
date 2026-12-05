#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "VocalAssistant.h"
#include "AuraLookAndFeel.h"

// Lista de sugestões com caixas de marcar (uma linha por decisão da IA)
class AiSuggestionList : public juce::Component
{
public:
    std::function<void()> onSelectionChanged;

    void setContent (const juce::StringArray& generalNotes, std::vector<VocalAssistant::Item>* itemsIn, const juce::String& intro = {})
    {
        rows.clear(); general.clear();
        items = itemsIn;
        introText = intro;
        for (auto& n : generalNotes) general.add (n);
        if (items != nullptr)
            for (size_t i = 0; i < items->size(); ++i)
            {
                auto row = std::make_unique<Row>();
                auto& it = (*items)[i];
                row->toggle.setButtonText (it.title + "  ->  " + it.value);
                row->toggle.setToggleState (it.selected, juce::dontSendNotification);
                row->toggle.setColour (juce::ToggleButton::textColourId, AuraColours::text);
                row->toggle.setColour (juce::ToggleButton::tickColourId, AuraColours::gold);
                row->toggle.onClick = [this, i] { (*items)[i].selected = rows[i]->toggle.getToggleState(); if (onSelectionChanged) onSelectionChanged(); };
                row->why.setText (it.why, juce::dontSendNotification);
                row->why.setFont (juce::Font (juce::FontOptions (12.5f)));
                row->why.setColour (juce::Label::textColourId, AuraColours::textDim);
                row->why.setJustificationType (juce::Justification::topLeft);
                row->why.setMinimumHorizontalScale (1.0f);
                addAndMakeVisible (row->toggle);
                addAndMakeVisible (row->why);
                rows.push_back (std::move (row));
            }
        layout();
        repaint();
    }

    void setAll (bool on)
    {
        if (items == nullptr) return;
        for (size_t i = 0; i < rows.size(); ++i) { rows[i]->toggle.setToggleState (on, juce::dontSendNotification); (*items)[i].selected = on; }
        if (onSelectionChanged) onSelectionChanged();
    }

    void layout()
    {
        const int w = juce::jmax (100, getWidth() - 12);
        int y = 8 + headerHeight (w);
        for (auto& r : rows)
        {
            r->toggle.setBounds (4, y, w, 24);
            y += 24;
            const int h = textHeight (r->why.getText(), r->why.getFont(), w - 34);
            r->why.setBounds (30, y, w - 34, h);
            y += h + 10;
        }
        setSize (getWidth(), juce::jmax (y + 6, getParentHeight()));
    }

    void paint (juce::Graphics& g) override
    {
        const int w = getWidth() - 12;
        int y = 8;
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        auto drawBlock = [&] (const juce::String& t, juce::Colour c)
        {
            const int h = textHeight (t, g.getCurrentFont(), w - 8);
            g.setColour (c);
            g.drawFittedText (t, 8, y, w - 8, h, juce::Justification::topLeft, 20, 1.0f);
            y += h + 6;
        };
        if (introText.isNotEmpty()) drawBlock (introText, AuraColours::text);
        for (auto& n : general) drawBlock (n, AuraColours::gold);
    }

private:
    struct Row { juce::ToggleButton toggle; juce::Label why; };

    static int textHeight (const juce::String& t, const juce::Font& f, int width)
    {
        juce::AttributedString as; as.append (t, f); as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl; tl.createLayout (as, (float) juce::jmax (40, width));
        return (int) std::ceil (tl.getHeight()) + 2;
    }

    int headerHeight (int w) const
    {
        const juce::Font f (juce::FontOptions (13.0f));
        int h = 0;
        if (introText.isNotEmpty()) h += textHeight (introText, f, w - 8) + 6;
        for (auto& n : general) h += textHeight (n, f, w - 8) + 6;
        return h;
    }

    std::vector<std::unique_ptr<Row>> rows;
    juce::StringArray general;
    juce::String introText;
    std::vector<VocalAssistant::Item>* items = nullptr;
};

// Painel da IA MIX: escuta a voz que entra no plugin, analisa e aplica as sugestões marcadas.
class AiMixPanel : public juce::Component, private juce::Timer
{
public:
    explicit AiMixPanel (AuraVocalProcessor& p) : proc (p)
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };

        title.setText ("IA MIX", juce::dontSendNotification);
        title.setFont (juce::Font (juce::FontOptions (24.0f).withStyle ("Bold")));
        title.setColour (juce::Label::textColourId, AuraColours::gold);
        addAndMakeVisible (title);

        subtitle.setText (u8 ("Seu produtor automático: escuta a voz, sugere a mixagem e você escolhe o que aplicar."), juce::dontSendNotification);
        subtitle.setFont (juce::Font (juce::FontOptions (13.0f)));
        subtitle.setColour (juce::Label::textColourId, AuraColours::textDim);
        addAndMakeVisible (subtitle);

        styleLabel.setText ("Estilo:", juce::dontSendNotification);
        styleLabel.setFont (juce::Font (juce::FontOptions (13.0f).withStyle ("Bold")));
        styleLabel.setColour (juce::Label::textColourId, AuraColours::text);
        addAndMakeVisible (styleLabel);

        int id = 1;
        for (auto& st : VocalAssistant::styles()) styleBox.addItem (u8 (st.name), id++);
        styleBox.setSelectedId (2, juce::dontSendNotification);
        styleBox.onChange = [this] { if (analysis.ok) showSuggestion(); };
        addAndMakeVisible (styleBox);

        listenButton.setButtonText (u8 ("Ouvir minha voz"));
        listenButton.onClick = [this] { toggleListening(); };
        addAndMakeVisible (listenButton);

        allButton.setButtonText (u8 ("Marcar tudo"));
        allButton.onClick = [this] { list.setAll (true); };
        noneButton.setButtonText (u8 ("Desmarcar tudo"));
        noneButton.onClick = [this] { list.setAll (false); };
        for (auto* b : { &allButton, &noneButton }) { b->setEnabled (false); addAndMakeVisible (*b); }

        applyButton.setButtonText (u8 ("Aplicar selecionadas"));
        applyButton.setEnabled (false);
        applyButton.onClick = [this] { applySelected(); };
        addAndMakeVisible (applyButton);

        closeButton.setButtonText ("Fechar");
        closeButton.onClick = [this] { proc.stopCapture(); setVisible (false); };
        addAndMakeVisible (closeButton);

        list.onSelectionChanged = [this] { updateApplyButton(); };
        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        list.setContent ({}, nullptr, u8 ("Como usar:\n"
                                          "1. Escolha o estilo da música.\n"
                                          "2. Clique em \"Ouvir minha voz\" e dê play na faixa de voz (no Cubase ou em qualquer DAW), "
                                          "ou cante no microfone se estiver usando o AURA sozinho.\n"
                                          "3. Depois de ~12 segundos a IA analisa e mostra cada sugestão com uma caixa de marcar.\n"
                                          "4. Desmarque o que não quiser e clique em \"Aplicar selecionadas\"."));
        status = u8 ("Pronto para ouvir.");
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.72f));
        auto card = cardBounds().toFloat();
        g.setColour (juce::Colour (0xff141416));
        g.fillRoundedRectangle (card, 12.0f);
        g.setColour (AuraColours::goldDark);
        g.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.2f);

        auto bar = progressBounds().toFloat();
        g.setColour (juce::Colour (0xff26252a));
        g.fillRoundedRectangle (bar, 4.0f);
        const float prog = proc.isCapturing() ? proc.captureProgress() : (analysis.ok ? 1.0f : 0.0f);
        g.setColour (AuraColours::gold);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, prog)), 4.0f);

        g.setColour (AuraColours::textDim);
        g.setFont (juce::Font (juce::FontOptions (12.5f)));
        g.drawText (status, progressBounds().translated (0, 12).withHeight (18), juce::Justification::centredLeft);

        g.setColour (juce::Colour (0xff0b0b0c));
        g.fillRoundedRectangle (viewport.getBounds().toFloat().expanded (2), 6.0f);
        g.setColour (AuraColours::panelEdge);
        g.drawRoundedRectangle (viewport.getBounds().toFloat().expanded (2), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto c = cardBounds().reduced (22, 18);
        title.setBounds (c.removeFromTop (30));
        subtitle.setBounds (c.removeFromTop (20));
        c.removeFromTop (12);
        auto row = c.removeFromTop (30);
        styleLabel.setBounds (row.removeFromLeft (56));
        styleBox.setBounds (row.removeFromLeft (260));
        row.removeFromLeft (12);
        listenButton.setBounds (row.removeFromLeft (190));
        c.removeFromTop (10);
        progressArea = c.removeFromTop (34);
        auto bottom = c.removeFromBottom (34);
        allButton.setBounds (bottom.removeFromLeft (120));
        bottom.removeFromLeft (8);
        noneButton.setBounds (bottom.removeFromLeft (130));
        closeButton.setBounds (bottom.removeFromRight (100));
        bottom.removeFromRight (10);
        applyButton.setBounds (bottom.removeFromRight (190));
        c.removeFromBottom (12);
        viewport.setBounds (c.reduced (2));
        list.setSize (viewport.getWidth() - viewport.getScrollBarThickness(), list.getHeight());
        list.layout();
    }

    void visibilityChanged() override { if (isVisible()) startTimerHz (20); else stopTimer(); }

    // usado pelos testes: analisa o que já foi capturado pelo processador
    void analyseCaptured() { analyse(); }

private:
    juce::Rectangle<int> cardBounds() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (760, getWidth() - 40), juce::jmin (520, getHeight() - 30)); }
    juce::Rectangle<int> progressBounds() const { return progressArea.withHeight (8); }

    void toggleListening()
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
        if (proc.isCapturing()) { analyse(); return; }
        proc.startCapture();
        listenButton.setButtonText (u8 ("Parar e analisar"));
        applyButton.setEnabled (false); allButton.setEnabled (false); noneButton.setEnabled (false);
        analysis = {};
        status = u8 ("Ouvindo... dê play na voz ou cante.");
        repaint();
    }

    void timerCallback() override
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
        if (listening && ! proc.isCapturing())   // a captura terminou sozinha (12 s)
            analyse();
        listening = proc.isCapturing();
        if (listening)
        {
            const float secs = proc.captureProgress() * (float) AuraVocalProcessor::captureSeconds;
            status = u8 ("Ouvindo... ") + juce::String (secs, 1) + " s"
                     + (proc.captureInputLevel() < 0.003f ? u8 ("  (sem sinal: dê play na faixa de voz)") : juce::String());
        }
        repaint();
    }

    void analyse()
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
        listening = false;
        double sr = 44100.0;
        auto audio = proc.takeCapture (sr);
        listenButton.setButtonText (u8 ("Ouvir de novo"));
        sampleRate = sr;
        analysis = VocalAssistant::analyse (audio, sr);
        if (! analysis.ok)
        {
            status = u8 ("Não ouvi voz suficiente (preciso de pelo menos 2 segundos cantando). Tente de novo.");
            list.setContent ({}, nullptr, status);
            applyButton.setEnabled (false);
            repaint();
            return;
        }
        showSuggestion();
    }

    void showSuggestion()
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
        suggestion = VocalAssistant::suggest (analysis, styleBox.getSelectedId() - 1, sampleRate);
        juce::StringArray general = suggestion.notes;
        general.add (u8 ("Ao aplicar, o MAGIC vai para 8 (os valores sugeridos valem exatamente nesse ponto)."));
        list.setContent (general, &suggestion.items);
        viewport.setViewPosition (0, 0);
        allButton.setEnabled (true); noneButton.setEnabled (true);
        updateApplyButton();
        status = u8 ("Análise pronta (") + juce::String (analysis.voicedSeconds, 1) + u8 (" s de voz). Marque o que quiser e clique em Aplicar selecionadas.");
        repaint();
    }

    void updateApplyButton()
    {
        int n = 0;
        for (auto& it : suggestion.items) n += it.selected ? 1 : 0;
        applyButton.setEnabled (n > 0);
        applyButton.setButtonText (juce::String::fromUTF8 ("Aplicar selecionadas (") + juce::String (n) + ")");
    }

    void applySelected()
    {
        std::vector<std::pair<juce::String, float>> values;
        for (auto& it : suggestion.items)
            if (it.selected) values.insert (values.end(), it.params.begin(), it.params.end());
        if (values.empty()) return;
        values.push_back ({ "magic", 0.8f });
        proc.applyValues (values);
        status = juce::String::fromUTF8 ("Mixagem aplicada! Compare no BYPASS. Você ainda pode ajustar qualquer knob.");
        repaint();
    }

    AuraVocalProcessor& proc;
    juce::Label title, subtitle, styleLabel;
    juce::ComboBox styleBox;
    juce::TextButton listenButton, allButton, noneButton, applyButton, closeButton;
    juce::Viewport viewport;
    AiSuggestionList list;
    juce::Rectangle<int> progressArea;
    juce::String status;
    bool listening = false;
    double sampleRate = 44100.0;
    VocalAssistant::Analysis analysis;
    VocalAssistant::Suggestion suggestion;
};
