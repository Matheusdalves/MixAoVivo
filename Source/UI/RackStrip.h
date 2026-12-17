// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "RackPage.h"

namespace mav
{

/** Medidor do ganho do automix (0 dB = topo). */
class GainShareMeter : public juce::Component
{
public:
    std::atomic<float>* source = nullptr;
    juce::Colour colour = Colours::automix;
    void tick()
    {
        const float g = source != nullptr ? source->load() : 1.0f;
        const float db = juce::Decibels::gainToDecibels (g, -40.0f);
        if (std::abs (db - shown) > 0.3f) { shown = db; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff060608));
        g.fillRect (r);
        const float norm = juce::jlimit (0.0f, 1.0f, (shown + 40.0f) / 40.0f);
        g.setColour (colour);
        auto inner = r.reduced (1.0f);
        g.fillRect (inner.withTop (inner.getBottom() - inner.getHeight() * norm));
        g.setColour (Colours::text.withAlpha (0.8f));
        g.setFont (uiFont (11.0f));
        g.drawText (juce::String (shown, 1), r, juce::Justification::centredTop);
    }
private:
    float shown = 0.0f;
};

//==============================================================================
/** BANDA AUTO de um rack: correção de volume (-9..+3 dB) e as 6 faixas do EQ (+-4 dB). */
class BandAutoView : public juce::Component
{
public:
    explicit BandAutoView (RackEngine& e) : engine (e) {}
    int rack = 0;
    void tick();
    void paint (juce::Graphics&) override;
private:
    RackEngine& engine;
    float gain = 0.0f, eq[6] {};
    bool on = false, locked = false, ref = false, active = false;
};

//==============================================================================
/** Um rack na Overview: faixa vertical (Overview 1 e 2) ou compacto (ALL).
    Faixa vertical, de cima para baixo: nome | INPUT (entrada, nome, automix) | A/B | medidor |
    ganho + knob | ON | 8 plugins | LTNC | OUTPUT (saída) | A/B | medidor | ganho + knob | MUTE */
class RackStrip : public juce::Component
{
public:
    enum class Style { Vertical, Compact };

    RackStrip (UIHost&, Style);

    void setRack (int index);
    int getRack() const { return rack; }
    void setView (int);   // 0 RACKS, 1 AUTOMIX, 2 DUCKER, 3 SOLO, 4 ANTI-MIC, 5 BANDA AUTO
    void setAutomixView (bool b) { setView (b ? 1 : 0); }
    void refresh();
    void tick();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    /** Abre a caixa de nome em cima do nome do rack (clicar e segurar). ENTER salva, ESC cancela,
        TAB salva e já abre o próximo rack, Shift+TAB o anterior. */
    void startRename();

private:
    void layoutVertical();
    void layoutCompact();
    /** Posição vertical ajustada: com altura acima de 945 (telas 16:10), os medidores e os slots crescem
        e o MUTE desce até a base. Com 945 devolve o próprio y (igual ao PC). */
    int Y (int y) const;
    int extraH() const { return juce::jmax (0, getHeight() - 945); }
    void slotClicked (int slot);

    UIHost& host;
    Style style;
    int rack = 0;
    int view = 0;
    bool editingOutB = false;
    juce::String inName, latencyText;

    /** Caixa de texto do nome: avisa o TAB em vez de mudar o foco. */
    struct NameEditor : juce::TextEditor
    {
        std::function<void (int dir)> onTab;
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k.getKeyCode() == juce::KeyPress::tabKey && onTab) { onTab (k.getModifiers().isShiftDown() ? -1 : 1); return true; }
            return juce::TextEditor::keyPressed (k);
        }
    };
    NameEditor nameEdit;
    bool renaming = false;
    void finishRename (bool save);

    Btn nameBtn, onBtn { "ON" }, muteBtn { "MUTE", Colours::mute };
    Btn slots[slotsPerRack];

    // vertical
    Btn inSel, amBox, inA { "A" }, inB { "B" }, outSel, outA { "A" }, outB { "B" };
    ScaleMeter inMeter, outMeter;
    ValueBox inValue, outValue;
    GainKnob inKnob, outKnob;

    // compacto
    Meter miniMeter;

    // automix
    ValueBox amWeight;
    Btn amOn { "AUTOMIX", Colours::automix }, amAuto { "AUTO", Colours::automix }, amMan { "MAN", Colours::accent }, amMute { "MUTE", Colours::mute };
    GainShareMeter amMeter;

    // DUCKER / SOLO / ANTI-MIC
    Btn dkVoice { "VOZ", Colours::ducker }, dkDuck { "ABAIXA", Colours::ducker };
    GainShareMeter dkMeter;
    Btn soloBtn { "SOLO", Colours::solo };
    Btn afbOff { "OFF", juce::Colour (0xff39393e) }, afbLive { "LIVE", Colours::antimic }, afbFixed { "FIXO", Colours::antimic }, afbClear { "CLEAR" };
    Btn notchBtns[8];
    juce::String notchCache;
    void updateNotches();

    // BANDA AUTO
    Btn bandLockBtn { "TRAVAR", Colours::warn };
    BandAutoView bandView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackStrip)
};

} // namespace mav
