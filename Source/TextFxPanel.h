#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "CommandParser.h"
#include "AuraLookAndFeel.h"

// Painel "TEXTO": digite o que quer ("adicione um delay", "voz de rádio") para um trecho marcado ou para a voz inteira.
class TextFxPanel : public juce::Component, private juce::Timer
{
public:
    explicit TextFxPanel (AuraVocalProcessor& p) : proc (p)
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
        auto styleLabel = [] (juce::Label& l, float size, juce::Colour c, bool bold = false)
        {
            l.setFont (juce::Font (bold ? juce::FontOptions (size).withStyle ("Bold") : juce::FontOptions (size)));
            l.setColour (juce::Label::textColourId, c);
        };

        title.setText (u8 ("COMANDO DE TEXTO"), juce::dontSendNotification);
        styleLabel (title, 22.0f, AuraColours::gold, true);
        subtitle.setText (u8 ("Marque um trecho e escreva o efeito (\"adicione um delay\", \"voz de rádio\"). Sem trecho, o texto ajusta a voz inteira."), juce::dontSendNotification);
        styleLabel (subtitle, 12.5f, AuraColours::textDim);
        timeLabel.setJustificationType (juce::Justification::centredLeft);
        styleLabel (timeLabel, 13.0f, AuraColours::text, true);
        selLabel.setJustificationType (juce::Justification::centredLeft);
        styleLabel (selLabel, 13.0f, AuraColours::gold);
        reply.setJustificationType (juce::Justification::topLeft);
        styleLabel (reply, 13.0f, AuraColours::text);
        listTitle.setText (u8 ("Trechos com efeito"), juce::dontSendNotification);
        styleLabel (listTitle, 12.5f, AuraColours::textDim, true);
        for (auto* l : { &title, &subtitle, &timeLabel, &selLabel, &reply, &listTitle }) addAndMakeVisible (*l);

        markIn.setButtonText (u8 ("Marcar início"));
        markOut.setButtonText (u8 ("Marcar fim"));
        clearSel.setButtonText (u8 ("Sem trecho"));
        markIn.onClick  = [this] { selStart = proc.hostTimeSeconds(); if (selEnd <= selStart) selEnd = -1; updateSelection(); };
        markOut.onClick = [this] { selEnd = proc.hostTimeSeconds(); if (selStart < 0 || selEnd <= selStart) { selStart = juce::jmax (0.0, selEnd - 4.0); } updateSelection(); };
        clearSel.onClick = [this] { selStart = selEnd = -1; updateSelection(); };

        input.setTextToShowWhenEmpty (u8 ("Ex.: adicione um delay  ·  voz de rádio de 0:10 até 0:15  ·  mais brilho"), AuraColours::textDim);
        input.setFont (juce::Font (juce::FontOptions (14.0f)));
        input.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0b0b0c));
        input.setColour (juce::TextEditor::textColourId, AuraColours::text);
        input.setColour (juce::TextEditor::outlineColourId, AuraColours::goldDark);
        input.onReturnKey = [this] { run (input.getText()); };
        applyButton.setButtonText ("Aplicar");
        applyButton.onClick = [this] { run (input.getText()); };

        const char* chipTexts[] = { "Delay", "Eco curto", "Rádio", "Telefone", "Reverb", "Robô", "Voz grave", "Voz fina",
                                    "Mais brilho", "Mais espaço", "Menos S", "Tirar efeitos" };
        const char* chipCmds[]  = { "adicione um delay", "eco curto", "voz de rádio", "voz de telefone", "reverb de igreja", "voz robótica",
                                    "voz grave", "voz fina", "mais brilho", "mais espaço", "menos S", "tira os efeitos do trecho" };
        for (int i = 0; i < 12; ++i)
        {
            auto* b = chips.add (new juce::TextButton (u8 (chipTexts[i])));
            const juce::String cmd = u8 (chipCmds[i]);
            b->onClick = [this, cmd] { input.setText (cmd, false); run (cmd); };
            addAndMakeVisible (b);
        }

        closeButton.setButtonText ("Fechar");
        closeButton.onClick = [this] { setVisible (false); };
        for (auto* b : { &markIn, &markOut, &clearSel, &applyButton, &closeButton }) addAndMakeVisible (*b);
        addAndMakeVisible (input);

        viewport.setViewedComponent (&listHolder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        reply.setText (u8 ("No Cubase: dê play, clique em \"Marcar início\" e \"Marcar fim\" no pedaço da voz (ou escreva os tempos no texto), "
                           "digite o efeito e aperte Enter. O efeito entra só naquele trecho, toda vez que a música passar por ele."), juce::dontSendNotification);
        updateSelection();
        rebuildList();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.72f));
        auto card = cardBounds().toFloat();
        g.setColour (juce::Colour (0xff141416));
        g.fillRoundedRectangle (card, 12.0f);
        g.setColour (AuraColours::goldDark);
        g.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.2f);
        g.setColour (juce::Colour (0xff0b0b0c));
        g.fillRoundedRectangle (viewport.getBounds().toFloat().expanded (2), 6.0f);
    }

    void resized() override
    {
        auto c = cardBounds().reduced (22, 16);
        title.setBounds (c.removeFromTop (28));
        subtitle.setBounds (c.removeFromTop (20));
        c.removeFromTop (8);
        auto row = c.removeFromTop (28);
        timeLabel.setBounds (row.removeFromLeft (210));
        markIn.setBounds (row.removeFromLeft (120)); row.removeFromLeft (6);
        markOut.setBounds (row.removeFromLeft (110)); row.removeFromLeft (6);
        clearSel.setBounds (row.removeFromLeft (100)); row.removeFromLeft (10);
        selLabel.setBounds (row);
        c.removeFromTop (10);
        row = c.removeFromTop (32);
        applyButton.setBounds (row.removeFromRight (100)); row.removeFromRight (8);
        input.setBounds (row);
        c.removeFromTop (8);
        auto chipArea = c.removeFromTop (60);
        const int perRow = 6, cw = (chipArea.getWidth() - (perRow - 1) * 6) / perRow;
        for (int i = 0; i < chips.size(); ++i)
            chips[i]->setBounds (chipArea.getX() + (i % perRow) * (cw + 6), chipArea.getY() + (i / perRow) * 30, cw, 26);
        c.removeFromTop (6);
        reply.setBounds (c.removeFromTop (48));
        closeButton.setBounds (c.removeFromBottom (30).removeFromRight (100));
        c.removeFromBottom (8);
        listTitle.setBounds (c.removeFromTop (18));
        viewport.setBounds (c.reduced (2));
        layoutList();
    }

    void visibilityChanged() override { if (isVisible()) { timerCallback(); startTimerHz (15); rebuildList(); input.grabKeyboardFocus(); } else stopTimer(); }

    // para testes: roda um comando como se tivesse sido digitado
    juce::String runCommand (const juce::String& text, double t0 = -1, double t1 = -1, bool clearSelection = false)
    {
        if (clearSelection) { selStart = selEnd = -1; updateSelection(); }
        if (t0 >= 0) { selStart = t0; selEnd = t1; updateSelection(); }
        run (text);
        return reply.getText();
    }

private:
    juce::Rectangle<int> cardBounds() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (820, getWidth() - 30), juce::jmin (540, getHeight() - 24)); }

    bool hasSelection() const { return selStart >= 0 && selEnd > selStart; }

    void updateSelection()
    {
        selLabel.setText (hasSelection() ? juce::String::fromUTF8 ("Trecho: ") + CommandParser::fmtTime (selStart) + juce::String::fromUTF8 (" → ") + CommandParser::fmtTime (selEnd)
                                         : selStart >= 0 ? juce::String::fromUTF8 ("Início em ") + CommandParser::fmtTime (selStart) + juce::String::fromUTF8 (" (marque o fim)")
                                                         : juce::String::fromUTF8 ("Sem trecho: o texto vale para a voz inteira"), juce::dontSendNotification);
    }

    void timerCallback() override
    {
        timeLabel.setText (juce::String::fromUTF8 ("Música em ") + CommandParser::fmtTime (proc.hostTimeSeconds())
                           + (proc.hostIsPlaying() ? juce::String::fromUTF8 ("  ▶") : juce::String::fromUTF8 ("  ■")), juce::dontSendNotification);
    }

    static juce::String describe (const RegionEffect& fx)
    {
        static const char* divs[] = { "1/4", "1/8", "1/8 D", "1/2" };
        juce::StringArray p;
        if (fx.radio) p.add (juce::String::fromUTF8 ("Rádio"));
        if (fx.phone) p.add ("Telefone");
        if (fx.robot) p.add (juce::String::fromUTF8 ("Robô"));
        if (std::abs (fx.pitch) > 0.01f) p.add (juce::String ("Tom ") + (fx.pitch > 0 ? "+" : "") + juce::String ((int) fx.pitch));
        if (fx.echo > 0) p.add (juce::String ("Eco ") + divs[juce::jlimit (0, 3, fx.echoDiv)]);
        if (fx.reverb > 0) p.add ("Reverb");
        return p.joinIntoString (", ");
    }

    void run (const juce::String& text)
    {
        auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
        if (text.trim().isEmpty()) return;
        const auto r = CommandParser::parse (text, hasSelection());

        if (! r.understood)
        {
            reply.setText (u8 ("Não entendi. Tente: \"adicione um delay\", \"voz de rádio\", \"voz de telefone\", \"voz robótica\", \"voz grave\", "
                               "\"reverb\", \"mais brilho\", \"menos S\", \"mais espaço\"."), juce::dontSendNotification);
            return;
        }
        if (r.needsRegion)
        {
            reply.setText (u8 ("Para esse efeito preciso de um trecho: dê play e use \"Marcar início\" / \"Marcar fim\", "
                               "ou escreva os tempos (\"de 0:10 até 0:15\"), ou \"na música toda\"."), juce::dontSendNotification);
            return;
        }

        if (r.regionMode)
        {
            double a = selStart, b = selEnd;
            if (r.hasTime) { a = r.t0; b = r.t1; }
            else if (r.wholeTrack) { a = 0.0; b = 24.0 * 3600.0; }
            if (! (b > a))
            {
                reply.setText (u8 ("Marque o trecho primeiro (início e fim) ou escreva os tempos no texto."), juce::dontSendNotification);
                return;
            }
            auto regions = proc.getRegions();
            const juce::String where = r.wholeTrack ? u8 ("na música toda") : u8 ("no trecho ") + CommandParser::fmtTime (a) + u8 (" → ") + CommandParser::fmtTime (b);
            if (r.clear)
            {
                const auto before = regions.size();
                regions.erase (std::remove_if (regions.begin(), regions.end(), [a, b] (const Region& rg) { return rg.start < b && rg.end > a; }), regions.end());
                proc.setRegions (regions);
                reply.setText (before == regions.size() ? u8 ("Não havia efeitos ") + where + "." : u8 ("Pronto: removi os efeitos ") + where + ".", juce::dontSendNotification);
            }
            else
            {
                bool merged = false;
                for (auto& rg : regions)
                    if (std::abs (rg.start - a) < 0.05 && std::abs (rg.end - b) < 0.05)
                    {
                        auto& fx = rg.fx;
                        fx.radio |= r.fx.radio; fx.phone |= r.fx.phone; fx.robot |= r.fx.robot;
                        if (r.fx.echo > 0) { fx.echo = r.fx.echo; fx.echoDiv = r.fx.echoDiv; }
                        if (r.fx.reverb > 0) fx.reverb = r.fx.reverb;
                        if (std::abs (r.fx.pitch) > 0.01f) fx.pitch = r.fx.pitch;
                        merged = true;
                    }
                if (! merged)
                {
                    if ((int) regions.size() >= maxRegions) { reply.setText (u8 ("Limite de 32 trechos. Remova algum antes."), juce::dontSendNotification); return; }
                    Region rg; rg.start = a; rg.end = b; rg.fx = r.fx;
                    regions.push_back (rg);
                }
                proc.setRegions (regions);
                reply.setText (u8 ("Pronto: ") + r.said.joinIntoString (", ") + " " + where + u8 (". Dê play nesse ponto para ouvir."), juce::dontSendNotification);
            }
            rebuildList();
            return;
        }

        // ajustes da voz inteira
        juce::StringArray done;
        auto setParam = [&] (const juce::String& id, float value)
        {
            if (auto* p = proc.apvts.getParameter (id))
            {
                auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
                const auto range = rp->getNormalisableRange();
                const float before = rp->convertFrom0to1 (rp->getValue());
                const float after = range.snapToLegalValue (juce::jlimit (range.start, range.end, value));
                rp->setValueNotifyingHost (rp->convertTo0to1 (after));
                if (std::abs (after - before) < 1e-4f)
                    done.add (rp->getName (20) + juce::String::fromUTF8 (after >= range.end - 1e-4f ? " já está no máximo" : after <= range.start + 1e-4f ? " já está no mínimo" : " sem mudança"));
                else
                    done.add (rp->getName (20) + " " + rp->getText (rp->convertTo0to1 (before), 10) + juce::String::fromUTF8 (" → ") + rp->getText (rp->convertTo0to1 (after), 10));
            }
        };
        for (auto& [id, d] : r.deltas)
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id)))
                setParam (id, p->convertFrom0to1 (p->getValue()) + d);
        for (auto& [id, v] : r.sets) setParam (id, v);
        reply.setText (u8 ("Pronto: ") + r.said.joinIntoString (", ") + "  (" + done.joinIntoString ("; ") + ")", juce::dontSendNotification);
    }

    void rebuildList()
    {
        rows.clear();
        auto regions = proc.getRegions();
        for (size_t i = 0; i < regions.size(); ++i)
        {
            auto row = std::make_unique<Row>();
            const auto rg = regions[i];
            const bool whole = rg.start <= 0.0 && rg.end >= 3600.0;
            row->label.setText ((whole ? juce::String::fromUTF8 ("Música toda") : CommandParser::fmtTime (rg.start) + juce::String::fromUTF8 (" → ") + CommandParser::fmtTime (rg.end))
                                + juce::String::fromUTF8 ("   ·   ") + describe (rg.fx), juce::dontSendNotification);
            row->label.setColour (juce::Label::textColourId, AuraColours::text);
            row->label.setFont (juce::Font (juce::FontOptions (13.0f)));
            row->select.setButtonText ("Selecionar");
            row->select.onClick = [this, rg] { selStart = rg.start; selEnd = rg.end; updateSelection(); };
            row->remove.setButtonText ("Remover");
            row->remove.onClick = [this, i]
            {
                auto r = proc.getRegions();
                if (i < r.size()) { r.erase (r.begin() + (long) i); proc.setRegions (r); }
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TextFxPanel> (this)] { if (safe) safe->rebuildList(); });
            };
            listHolder.addAndMakeVisible (row->label);
            listHolder.addAndMakeVisible (row->select);
            listHolder.addAndMakeVisible (row->remove);
            rows.push_back (std::move (row));
        }
        if (rows.empty())
        {
            empty.setText (juce::String::fromUTF8 ("Nenhum trecho ainda."), juce::dontSendNotification);
            empty.setColour (juce::Label::textColourId, AuraColours::textDim);
            listHolder.addAndMakeVisible (empty);
        }
        else empty.setVisible (false);
        layoutList();
    }

    void layoutList()
    {
        const int w = juce::jmax (100, viewport.getWidth() - viewport.getScrollBarThickness());
        int y = 4;
        for (auto& r : rows)
        {
            r->label.setBounds (8, y, w - 200, 26);
            r->select.setBounds (w - 186, y + 1, 90, 24);
            r->remove.setBounds (w - 90, y + 1, 82, 24);
            y += 30;
        }
        empty.setBounds (8, 4, w - 16, 24);
        listHolder.setSize (w, juce::jmax (y + 4, viewport.getHeight()));
    }

    struct Row { juce::Label label; juce::TextButton select, remove; };

    AuraVocalProcessor& proc;
    juce::Label title, subtitle, timeLabel, selLabel, reply, listTitle, empty;
    juce::TextButton markIn, markOut, clearSel, applyButton, closeButton;
    juce::OwnedArray<juce::TextButton> chips;
    juce::TextEditor input;
    juce::Viewport viewport;
    juce::Component listHolder;
    std::vector<std::unique_ptr<Row>> rows;
    double selStart = -1, selEnd = -1;
};
