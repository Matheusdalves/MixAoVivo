// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Theme.h"
#include "Common/Text.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <functional>

namespace mav
{

//==============================================================================
/** Botão chapado do rack: texto, cor quando ligado, clique direito opcional. */
class Btn : public juce::Button
{
public:
    explicit Btn (const juce::String& text = {}, juce::Colour onCol = Colours::accent)
        : Button (text), onColour (onCol) {}

    juce::Colour onColour, offColour { Colours::control }, textColour { Colours::text };
    float fontSize = 14.0f;
    bool bold = true;
    juce::String subText;               // segunda linha (menor)
    juce::Justification just = juce::Justification::centred;
    std::function<void (const juce::MouseEvent&)> onRightClick;
    std::function<void()> onDoubleClick;
    juce::Colour stripe = juce::Colours::transparentBlack; // faixa de cor à esquerda
    juce::Colour border = juce::Colours::transparentBlack, onBorder = juce::Colours::transparentBlack;
    juce::Colour onText = juce::Colours::transparentBlack; // cor do texto quando ligado (transparente = automática)
    bool chevron = false;  // desenha a setinha de menu à direita
    float corner = 7.0f;

    void setOn (bool b) { setToggleState (b, juce::dontSendNotification); }
    bool isOn() const   { return getToggleState(); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        auto bg = getToggleState() ? onColour : offColour;
        if (! isEnabled()) bg = bg.withMultipliedAlpha (0.4f);
        else if (down)     bg = bg.brighter (0.25f);
        else if (over)     bg = bg.brighter (0.1f);
        g.setColour (bg);
        g.fillRoundedRectangle (r, corner);
        auto bc = getToggleState() && ! onBorder.isTransparent() ? onBorder : border;
        if (bc.isTransparent() && ! getToggleState() && bg.getAlpha() > 0x40) bc = Colours::edgeSoft; // contorno discreto do visual novo
        if (! bc.isTransparent())
        {
            g.setColour (bc);
            g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.2f);
        }
        if (chevron)
        {
            auto cr = r.removeFromRight (26.0f).withSizeKeepingCentre (12.0f, 7.0f);
            juce::Path p;
            p.startNewSubPath (cr.getX(), cr.getY());
            p.lineTo (cr.getCentreX(), cr.getBottom());
            p.lineTo (cr.getRight(), cr.getY());
            g.setColour (textColour.withAlpha (0.8f));
            g.strokePath (p, juce::PathStrokeType (1.6f));
        }

        if (! stripe.isTransparent())
        {
            g.setColour (stripe);
            g.fillRoundedRectangle (r.withWidth (5.0f), 2.0f);
            r.removeFromLeft (6.0f);
        }

        auto tc = getToggleState() && onColour.getPerceivedBrightness() > 0.6f ? juce::Colours::black : textColour;
        if (getToggleState() && ! onText.isTransparent()) tc = onText;
        if (! isEnabled()) tc = tc.withMultipliedAlpha (0.5f);
        g.setColour (tc);
        auto tr = r.reduced (4.0f, 1.0f);
        if (subText.isNotEmpty())
        {
            g.setFont (uiFont (fontSize, bold));
            g.drawFittedText (getButtonText(), tr.removeFromTop (tr.getHeight() * 0.55f).toNearestInt(), just, 1, 0.8f);
            g.setColour (tc.withMultipliedAlpha (0.7f));
            g.setFont (uiFont (fontSize * 0.8f));
            g.drawFittedText (subText, tr.toNearestInt(), just, 1, 0.8f);
        }
        else
        {
            g.setFont (uiFont (fontSize, bold));
            g.drawFittedText (getButtonText(), tr.toNearestInt(), just, 2, 0.75f);
        }
    }

    std::function<void()> onLongPress;  // clicar e segurar (0,6 s sem arrastar)

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onRightClick) { onRightClick (e); return; }
        if (onLongPress && ! e.mods.isPopupMenu()) longPress.startTimer (600);
        Button::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 6) longPress.stopTimer();
        Button::mouseDrag (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        longPress.stopTimer();
        Button::mouseUp (e);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (onDoubleClick && ! e.mods.isPopupMenu()) onDoubleClick();
        else Button::mouseDoubleClick (e);
    }

private:
    struct LongPress : juce::Timer
    {
        explicit LongPress (Btn& b) : owner (b) {}
        void timerCallback() override { stopTimer(); if (owner.onLongPress) owner.onLongPress(); }
        Btn& owner;
    };
    LongPress longPress { *this };
};

//==============================================================================
/** Medidor de pico com queda suave; lê um atomic<float> alimentado pela thread de áudio. */
class Meter : public juce::Component
{
public:
    std::atomic<float>* source = nullptr;
    std::atomic<bool>* clip = nullptr;
    bool horizontal = false;
    bool showScale = false;

    void tick()
    {
        float pk = 0.0f;
        if (source != nullptr) pk = source->exchange (0.0f, std::memory_order_relaxed);
        const float db = juce::Decibels::gainToDecibels (pk, -60.0f);
        level = db > level ? db : juce::jmax (-60.0f, level - 1.6f);
        const bool c = clip != nullptr && clip->load();
        if (std::abs (level - shown) > 0.2f || c != clipShown) { shown = level; clipShown = c; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff060608));
        g.fillRect (r);
        const float norm = juce::jlimit (0.0f, 1.0f, (shown + 60.0f) / 60.0f);
        auto colourFor = [] (float n) { return n > 0.9f ? Colours::meterHigh : n > 0.75f ? Colours::meterMid : Colours::meterLow; };

        if (horizontal)
        {
            auto bar = r.reduced (1.0f).withWidth ((r.getWidth() - 2.0f) * norm);
            g.setGradientFill (juce::ColourGradient (Colours::meterLow, r.getX(), 0, Colours::meterHigh, r.getRight(), 0, false));
            g.fillRect (bar);
        }
        else
        {
            auto inner = r.reduced (1.0f);
            const float h = inner.getHeight() * norm;
            g.setColour (colourFor (norm));
            juce::ColourGradient grad (Colours::meterHigh, 0, inner.getY(), Colours::meterLow, 0, inner.getBottom(), false);
            grad.addColour (0.25, Colours::meterMid);
            g.setGradientFill (grad);
            g.fillRect (inner.withTop (inner.getBottom() - h));
            if (clipShown)
            {
                g.setColour (Colours::meterHigh);
                g.fillRect (inner.withHeight (3.0f));
            }
        }
    }

    void mouseDown (const juce::MouseEvent&) override { if (clip != nullptr) clip->store (false); }

private:
    float level = -60.0f, shown = -60.0f;
    bool clipShown = false;
};

//==============================================================================
/** Valor em dB: arraste para cima/baixo, duplo clique zera, Ctrl/Cmd+arraste = ajuste fino. */
class ValueBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    float value = 0.0f, minV = -60.0f, maxV = 24.0f, defaultV = 0.0f;
    juce::String suffix { " dB" };
    juce::String caption;
    int decimals = 1;
    bool showPlus = true;
    bool pill = false;      // estilo "pílula" (valor do knob)
    juce::Colour colour = Colours::text;
    std::function<void (float)> onChange;

    void setValue (float v) { v = juce::jlimit (minV, maxV, v); if (v != value) { value = v; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        if (pill)
        {
            g.setColour (juce::Colour (0xff0c0c0e));
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (juce::Colour (0xff2c2c2e));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
            g.setColour (isEnabled() ? colour : colour.withAlpha (0.4f));
            g.setFont (uiFont (r.getHeight() * 0.55f));
            g.drawText (juce::String (value, decimals), r, juce::Justification::centred);
            return;
        }
        g.setColour (juce::Colour (0xff08080a));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (Colours::stripEdge);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        if (caption.isNotEmpty())
        {
            g.setColour (Colours::textDim);
            g.setFont (uiFont (11.0f));
            g.drawText (caption, r.removeFromTop (r.getHeight() * 0.42f), juce::Justification::centred);
        }
        g.setColour (isEnabled() ? colour : colour.withAlpha (0.4f));
        g.setFont (uiFont (juce::jmin (15.0f, r.getHeight() * 0.75f), true));
        g.drawText ((value > 0 && showPlus ? "+" : "") + juce::String (value, decimals) + suffix, r, juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override { startValue = value; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float range = maxV - minV;
        const float sens = e.mods.isCommandDown() || e.mods.isShiftDown() ? 1200.0f : 250.0f;
        set (startValue - (float) e.getDistanceFromDragStartY() * range / sens);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { set (defaultV); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        set (value + (w.deltaY > 0 ? 0.5f : -0.5f) * (decimals == 0 ? 2.0f : 1.0f));
    }

private:
    void set (float v)
    {
        const float step = decimals == 0 ? 1.0f : 0.1f;
        v = juce::jlimit (minV, maxV, std::round (v / step) * step);
        if (v != value) { value = v; repaint(); if (onChange) onChange (v); }
    }
    float startValue = 0.0f;
};

//==============================================================================
/** Visual novo: cartão arredondado (preenchido) e contorno arredondado. */
inline void fillCard (juce::Graphics& g, juce::Rectangle<int> r, float radius = 14.0f) { g.fillRoundedRectangle (r.toFloat(), radius); }
inline void fillCard (juce::Graphics& g, int x, int y, int w, int h, float radius = 14.0f) { fillCard (g, { x, y, w, h }, radius); }
inline void drawCard (juce::Graphics& g, juce::Rectangle<int> r, float radius = 14.0f) { g.drawRoundedRectangle (r.toFloat().reduced (0.5f), radius, 1.0f); }
inline void drawCard (juce::Graphics& g, int x, int y, int w, int h, float radius = 14.0f) { drawCard (g, { x, y, w, h }, radius); }

//==============================================================================
/** Título de seção (faixa cinza com texto). */
inline void drawHeader (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, float size = 14.0f)
{
    g.setColour (Colours::panelLight);
    g.fillRect (r);
    g.setColour (Colours::textDim);
    g.setFont (uiFont (size, true));
    g.drawText (text, r.reduced (8, 0), juce::Justification::centredLeft);
}

/** Caixa de texto assíncrona (sem loops modais). */
inline void askText (const juce::String& title, const juce::String& prompt, const juce::String& initial,
                     std::function<void (const juce::String&)> done)
{
    auto* w = new juce::AlertWindow (title, prompt, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("t", initial);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r)
    {
        if (r == 1 && done) done (w->getTextEditorContents ("t").trim());
    }), true);
}

inline void confirm (const juce::String& title, const juce::String& msg, std::function<void()> yes)
{
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, title, msg, "Sim", "Cancelar", nullptr,
        juce::ModalCallbackFunction::create ([yes] (int r) { if (r == 1 && yes) yes(); }));
}

inline juce::Colour rackPalette (int i)
{
    static const juce::uint32 p[] = { 0xff3a3f47, 0xffe0393e, 0xffe8803d, 0xffe8c547, 0xff35c759, 0xff2fb5a0,
                                      0xff1ea7e1, 0xff4f6fe0, 0xff9b6bd6, 0xffd96bb5, 0xff8a6a4b, 0xff9aa3ad };
    return juce::Colour (p[(size_t) juce::jlimit (0, 11, i)]);
}

} // namespace mav
