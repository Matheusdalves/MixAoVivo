// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace mav
{

/** Cores do Mix Ao Vivo (visual black: fundo quase preto, cartões arredondados, contornos coloridos). */
namespace Colours
{
    inline const juce::Colour background { 0xff070708 };
    inline const juce::Colour panel      { 0xff0f0f12 };
    inline const juce::Colour panelLight { 0xff16161a };
    inline const juce::Colour strip      { 0xff0f0f12 };
    inline const juce::Colour stripEdge  { 0xff1f1f25 };
    inline const juce::Colour control    { 0xff16161a };
    inline const juce::Colour controlHi  { 0xff26262d };
    inline const juce::Colour text       { 0xffececf1 };
    inline const juce::Colour textDim    { 0xff8b8b96 };
    inline const juce::Colour accent     { 0xff4f7dff }; // azul ativo
    inline const juce::Colour on         { 0xff3ddc84 }; // verde ON
    inline const juce::Colour mute       { 0xffff4d5e }; // vermelho mute
    inline const juce::Colour warn       { 0xfff5a742 };
    inline const juce::Colour safe       { 0xfff5c542 };
    inline const juce::Colour meterLow   { 0xff3ddc84 };
    inline const juce::Colour meterMid   { 0xfff5c542 };
    inline const juce::Colour meterHigh  { 0xffff4d5e };
    inline const juce::Colour pluginSlot { 0xff141418 };
    inline const juce::Colour automix    { 0xff8b6cff };
    inline const juce::Colour ducker     { 0xffff9f2e }; // laranja
    inline const juce::Colour solo       { 0xfff5c542 }; // amarelo
    inline const juce::Colour antimic    { 0xffff4d5e }; // vermelho
    inline const juce::Colour bandauto   { 0xff2fd4bf }; // verde-água
    inline const juce::Colour edgeSoft   { 0xff26262d }; // contorno dos botões
}

inline juce::Font uiFont (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

class Theme : public juce::LookAndFeel_V4
{
public:
    Theme()
    {
        setColourScheme ({ Colours::background, Colours::panel, Colours::strip,
                           Colours::stripEdge, Colours::text, Colours::control,
                           Colours::text, Colours::accent, Colours::text });

        setColour (juce::TextButton::buttonColourId, Colours::control);
        setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        setColour (juce::TextButton::textColourOffId, Colours::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, Colours::control);
        setColour (juce::ComboBox::outlineColourId, Colours::stripEdge);
        setColour (juce::Slider::thumbColourId, Colours::text);
        setColour (juce::Slider::trackColourId, Colours::stripEdge);
        setColour (juce::Label::textColourId, Colours::text);
        setColour (juce::TextEditor::backgroundColourId, Colours::control);
        setColour (juce::TextEditor::outlineColourId, Colours::stripEdge);
        setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
        setColour (juce::PopupMenu::backgroundColourId, Colours::panelLight);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.45f));
        setColour (juce::ResizableWindow::backgroundColourId, Colours::background);
        setColour (juce::ScrollBar::thumbColourId, Colours::controlHi);
        setColour (juce::ListBox::backgroundColourId, Colours::panel);
        setColour (juce::ToggleButton::tickColourId, Colours::accent);
        setColour (juce::AlertWindow::backgroundColourId, Colours::panelLight);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return uiFont (juce::jmin (14.0f, (float) buttonHeight * 0.55f));
    }

    juce::Font getPopupMenuFont() override { return uiFont (15.0f); }
};

} // namespace mav
