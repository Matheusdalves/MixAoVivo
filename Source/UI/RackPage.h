// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"

namespace mav
{

/** Menu PRESET do rack (carregar/salvar preset, copiar, renomear, cor, limpar). Usado pela barra de cima. */
void showRackPresetMenu (UIHost&, juce::Component* anchor);

//==============================================================================
/** Medidor vertical com escala de dB à esquerda (0, -10 ... -60, -inf). */
class ScaleMeter : public juce::Component
{
public:
    std::atomic<float>* sources[2] { nullptr, nullptr };
    std::atomic<bool>* clip = nullptr;
    float labelW = 0.0f, fontSize = 11.0f, barW = 5.0f; // labelW 0 = layout da página RACK
    void tick();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (clip) clip->store (false); }
    static float dbToY (float db, float top, float bottom);
private:
    float level[2] { -100.0f, -100.0f }, shown[2] { -100.0f, -100.0f };
};

/** Knob de ganho (preto, com marcas em volta; 0 dB no topo). */
class GainKnob : public juce::Component
{
public:
    float value = 0.0f, minV = -24.0f, maxV = 24.0f;
    std::function<void (float)> onChange;
    void setValue (float v) { v = juce::jlimit (minV, maxV, v); if (v != value) { value = v; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { start = value; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { set (0.0f); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void set (float v);
    float start = 0.0f;
};

/** Fader do Touch and Slide: controla o último parâmetro mexido no plugin selecionado. */
class TouchFader : public juce::Component
{
public:
    float value = 0.0f;   // 0..1
    std::function<void (float)> onChange;
    std::function<void (bool)> onGesture;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onGesture) onGesture (false); }
private:
    juce::Rectangle<float> track() const;
    float start = 0.0f;
};

//==============================================================================
/** Página RACK, no layout do rack performer:
    INPUT | 8 slots ADD PLUGIN | plugin aberto | TOUCH AND SLIDE | OUTPUT */
class RackPage : public juce::Component
{
public:
    explicit RackPage (UIHost&);
    ~RackPage() override;
    void refresh();
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    /** Área onde a janela do plugin aparece embutida (coordenadas da página). */
    juce::Rectangle<int> getEditorBounds() const { return editorBody; }

private:
    class SlotBox;
    void selectSlot (int slot);

    UIHost& host;
    juce::Rectangle<int> inputPanel, slotsPanel, editorPanel, editorBody, touchPanel, outputPanel;

    // INPUT
    Btn inSel, inA { "A" }, inB { "B" }, onBtn { "ON", juce::Colour (0xff0f3d14) };
    ScaleMeter inMeter;
    ValueBox inValue;
    GainKnob inKnob;

    // Slots
    juce::OwnedArray<SlotBox> slots;

    Btn windowBtn;

    // TOUCH AND SLIDE
    Btn paramPill;
    TouchFader fader;
    int faderParam = -1;
    juce::AudioPluginInstance* faderPlugin = nullptr;

    // OUTPUT
    Btn outSel, automixBtn { "Automix", Colours::automix }, outA { "A" }, outB { "B" }, muteBtn { "MUTE", Colours::mute };
    ScaleMeter outMeter;
    ValueBox outValue;
    GainKnob outKnob;
    bool editingOutB = false;
    juce::String latencyText;
};

} // namespace mav
