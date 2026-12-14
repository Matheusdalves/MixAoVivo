// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace mav
{

/** Cores do Mix Ao Vivo (visual escuro de rack de show). */
namespace Colours
{
    inline const juce::Colour background { 0xff0e0f11 };
    inline const juce::Colour panel      { 0xff17181b };
    inline const juce::Colour panelLight { 0xff1f2125 };
    inline const juce::Colour strip      { 0xff1b1c20 };
    inline const juce::Colour stripEdge  { 0xff2a2c31 };
    inline const juce::Colour control    { 0xff2a2c31 };
    inline const juce::Colour controlHi  { 0xff36393f };
    inline const juce::Colour text       { 0xffe4e6ea };
    inline const juce::Colour textDim    { 0xff8b9099 };
    inline const juce::Colour accent     { 0xff1ea7e1 }; // azul ativo
    inline const juce::Colour on         { 0xff35c759 }; // verde ON
    inline const juce::Colour mute       { 0xffe0393e }; // vermelho mute
    inline const juce::Colour warn       { 0xffe8a33d };
    inline const juce::Colour safe       { 0xffe8c547 };
    inline const juce::Colour meterLow   { 0xff35c759 };
    inline const juce::Colour meterMid   { 0xffe8c547 };
    inline const juce::Colour meterHigh  { 0xffe0393e };
    inline const juce::Colour pluginSlot { 0xff25272c };
    inline const juce::Colour automix    { 0xff9b6bd6 };
    inline const juce::Colour ducker     { 0xffe8892b }; // laranja
    inline const juce::Colour solo       { 0xffe6c229 }; // amarelo
    inline const juce::Colour antimic    { 0xffe0503c }; // vermelho
    inline const juce::Colour bandauto   { 0xff2fb5a5 }; // verde-água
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
