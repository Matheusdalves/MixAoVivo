// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"
#include "Theme.h"

namespace mav
{

/** Copiar / colar preset de rack (estilo rack performer): COPIAR PRESET guarda o rack inteiro na memória do app;
    COLAR PRESET abre a janela PRESET SCOPE, onde se marca o que colar. Tudo na thread de mensagens (não pesa no áudio). */
namespace RackCopy
{

/** As opções da janela PRESET SCOPE, cada uma com os bits de CopyItem que cola (textos em UTF-8). */
struct ScopeOption { const char* label; const char* hint; juce::uint32 bits; };

inline const std::array<ScopeOption, 10>& scopeOptions()
{
    static const std::array<ScopeOption, 10> o {{
        { "Plug-ins",       "Os 8 plugins com os ajustes",       CopyItem::allPlugins },
        { "Input Gain",     "Ganho de entrada",                  1u << CopyItem::InGain },
        { "Output Gain",    "Ganho de sa\xc3\xad" "da",          1u << CopyItem::OutGain },
        { "Mute",           "MUTE do rack",                      1u << CopyItem::Mute },
        { "Rack ON",        "ON / OFF do rack",                  1u << CopyItem::On },
        { "Automix",        "Liga, modo e peso",                 1u << CopyItem::Automix },
        { "Name / Color",   "Nome e cor do rack",                (1u << CopyItem::Name) | (1u << CopyItem::Colour) },
        { "Input A/B",      "Patch de entrada",                  1u << CopyItem::Inputs },
        { "Output A/B",     "Patch de sa\xc3\xad" "da",          1u << CopyItem::Outputs },
        { "LTN/Link Group", "Latency Group e Link Group",        1u << CopyItem::Groups },
    }};
    return o;
}

/** Opção grande de marcar, no visual escuro do app (quadrado com check azul + texto de ajuda). */
class ScopeCheck : public juce::Button
{
public:
    ScopeCheck (const juce::String& text, const juce::String& hintText) : juce::Button (text), hint (hintText)
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        g.setColour (on ? Colours::accent.withAlpha (0.16f) : (over ? Colours::controlHi : Colours::control).withAlpha (0.6f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? Colours::accent : Colours::stripEdge.brighter (0.2f));
        g.drawRoundedRectangle (r, 5.0f, 1.2f);

        auto box = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.26f);
        g.setColour (juce::Colour (0xff08090a));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (on ? Colours::accent : Colours::textDim);
        g.drawRoundedRectangle (box, 3.0f, 1.4f);
        if (on)
        {
            juce::Path p;
            p.startNewSubPath (box.getX() + box.getWidth() * 0.22f, box.getCentreY());
            p.lineTo (box.getX() + box.getWidth() * 0.42f, box.getBottom() - box.getHeight() * 0.24f);
            p.lineTo (box.getRight() - box.getWidth() * 0.18f, box.getY() + box.getHeight() * 0.22f);
            g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        auto tr = r.withTrimmedRight (6.0f);
        if (hint.isEmpty())
        {
            g.setColour (on ? juce::Colours::white : Colours::text);
            g.setFont (uiFont (15.0f, true));
            g.drawText (getButtonText(), tr, juce::Justification::centredLeft);
            return;
        }
        g.setColour (on ? juce::Colours::white : Colours::text);
        g.setFont (uiFont (15.0f, true));
        g.drawText (getButtonText(), tr.removeFromTop (tr.getHeight() * 0.56f), juce::Justification::bottomLeft);
        g.setColour (Colours::textDim);
        g.setFont (uiFont (11.5f));
        g.drawText (hint, tr, juce::Justification::topLeft);
    }

private:
    juce::String hint;
};

/** Janela PRESET SCOPE: o que colar do preset copiado. */
class ScopeDialog : public juce::Component
{
public:
    ScopeDialog (UIHost& h, int targetRack) : host (h), rack (targetRack)
    {
        for (auto& o : scopeOptions())
        {
            auto* c = checks.add (new ScopeCheck (o.label, juce::String::fromUTF8 (o.hint)));
            c->setToggleState ((lastItems & o.bits) == o.bits, juce::dontSendNotification);
            c->onClick = [this] { syncAll(); };
            addAndMakeVisible (c);
        }
        addAndMakeVisible (selectAll);
        selectAll.onClick = [this]
        {
            for (auto* c : checks) c->setToggleState (selectAll.getToggleState(), juce::dontSendNotification);
        };
        syncAll();

        for (auto* b : { &okBtn, &cancelBtn }) addAndMakeVisible (b);
        okBtn.setColour (juce::TextButton::buttonColourId, Colours::accent);
        okBtn.onClick = [this] { paste(); };
        cancelBtn.onClick = [this] { close(); };
        setWantsKeyboardFocus (true);
        setSize (620, 370);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::panel);
        auto head = getLocalBounds().removeFromTop (headH);
        g.setColour (Colours::panelLight);
        g.fillRect (head);
        auto hr = head.reduced (18, 0);
        g.setColour (Colours::text);
        g.setFont (uiFont (20.0f, true));
        g.drawText ("PRESET SCOPE", hr.removeFromTop (34).withTrimmedTop (8), juce::Justification::centredLeft);
        const auto& cb = host.show.rackClipboard;
        g.setColour (Colours::textDim);
        g.setFont (uiFont (13.0f));
        g.drawText ("Do rack " + juce::String ((int) cb.getProperty ("index", 0) + 1) + "  " + cb["name"].toString()
                        + juce::String::fromUTF8 ("    \xe2\x86\x92    rack ") + juce::String (rack + 1) + "  " + host.engine.getRack (rack).name,
                    hr, juce::Justification::topLeft);
        g.setColour (Colours::stripEdge);
        g.drawHorizontalLine (head.getBottom(), 0.0f, (float) getWidth());

        g.setColour (Colours::textDim);
        g.setFont (uiFont (12.0f));
        g.drawFittedText (juce::String::fromUTF8 ("Colar troca s\xc3\xb3 o que estiver marcado no rack de destino. Errou? O UNDO da p\xc3\xa1gina SHOW desfaz."),
                          noteArea, juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedTop (headH).reduced (18, 14);
        const int cols = 3, gap = 8, rowH = 50;
        auto grid = r.removeFromTop (4 * rowH);
        const int cw = (grid.getWidth() - gap * (cols - 1)) / cols;
        for (int i = 0; i < checks.size(); ++i)
            checks[i]->setBounds (grid.getX() + (i % cols) * (cw + gap), grid.getY() + (i / cols) * rowH, cw, rowH - 6);
        auto bottom = r.removeFromBottom (38);
        cancelBtn.setBounds (bottom.removeFromRight (120).reduced (0, 2));
        bottom.removeFromRight (10);
        okBtn.setBounds (bottom.removeFromRight (120).reduced (0, 2));
        bottom.removeFromRight (14);
        selectAll.setBounds (bottom.removeFromLeft (cw));
        noteArea = r.reduced (2, 0);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::returnKey) { paste(); return true; }
        if (k == juce::KeyPress::escapeKey) { close(); return true; }
        return false;
    }

    /** Lembra a última escolha (na primeira vez: plugins e ganhos). */
    static inline juce::uint32 lastItems = CopyItem::allPlugins | (1u << CopyItem::InGain) | (1u << CopyItem::OutGain);

private:
    static constexpr int headH = 62;

    void syncAll()
    {
        bool all = true;
        for (auto* c : checks) all = all && c->getToggleState();
        selectAll.setToggleState (all, juce::dontSendNotification);
    }

    juce::uint32 chosen() const
    {
        juce::uint32 items = 0;
        for (int i = 0; i < checks.size(); ++i)
            if (checks[i]->getToggleState()) items |= scopeOptions()[(size_t) i].bits;
        return items;
    }

    void paste()
    {
        const auto items = chosen();
        if (items != 0)
        {
            lastItems = items;
            host.show.pasteRack (rack, items);
            host.refreshAll();
        }
        close();
    }

    void close()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    }

    UIHost& host;
    int rack;
    juce::OwnedArray<ScopeCheck> checks;
    ScopeCheck selectAll { "Select All", {} };
    juce::TextButton okBtn { "OK" }, cancelBtn { "CANCELAR" };
    juce::Rectangle<int> noteArea;
};

inline void showScopeDialog (UIHost& host, int rack)
{
    if (! host.show.hasRackClipboard()) return;
    juce::DialogWindow::LaunchOptions o;
    auto* d = new ScopeDialog (host, rack);
    o.content.setOwned (d);
    o.dialogTitle = "Colar preset";
    o.dialogBackgroundColour = Colours::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
    d->grabKeyboardFocus();
}

/** Ids usados: base e base + 1. */
inline void addMenuItems (juce::PopupMenu& m, UIHost& host, int base)
{
    auto& show = host.show;
    m.addItem (base, "Copiar preset");
    juce::String from;
    if (show.hasRackClipboard())
        from = "   (" + juce::String (show.rackClipboardSource() + 1) + " " + show.rackClipboard["name"].toString() + ")";
    m.addItem (base + 1, "Colar preset..." + from, show.hasRackClipboard() && ! host.isLocked());
}

/** Trata o item escolhido. Devolve true se era um item de copiar/colar. */
inline bool handleMenuResult (UIHost& host, int rack, int res, int base)
{
    if (res == base)          host.show.copyRackToClipboard (rack);
    else if (res == base + 1) showScopeDialog (host, rack);
    else return false;
    return true;
}

} // namespace RackCopy
} // namespace mav
