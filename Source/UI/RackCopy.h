// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"
#include "Theme.h"

namespace mav
{

/** Copiar / colar racks (igual ao rack performer): COPIAR guarda o rack inteiro na memória do app;
    COLAR TUDO cola plugins + ajustes; COLAR SÓ cola um item; COLAR ESCOLHENDO abre a janela para marcar
    vários itens e vários racks de destino. Tudo na thread de mensagens (não pesa no áudio). */
namespace RackCopy
{

inline juce::String itemName (const Show& show, int item)
{
    if (item < slotsPerRack)
    {
        const auto n = show.clipboardPluginName (item);
        return "Plugin " + juce::String (item + 1) + ":  " + (n.isNotEmpty() ? n : juce::String ("(vazio - apaga o slot)"));
    }
    switch (item)
    {
        case CopyItem::InGain:  return "Ganho de entrada (IN)";
        case CopyItem::OutGain: return "Ganho de saída (OUT)"_t;
        case CopyItem::Automix: return "AUTOMIX (liga, modo e peso)";
        case CopyItem::Mute:    return "MUTE";
        case CopyItem::On:      return "Rack ON / OFF";
        case CopyItem::Name:    return "Nome do rack";
        case CopyItem::Colour:  return "Cor do rack";
        case CopyItem::Inputs:  return "Entradas (patch IN A / B)";
        case CopyItem::Outputs: return "Saídas (patch OUT A / B)"_t;
        case CopyItem::Groups:  return "Latency Group e Link Group";
        default: return {};
    }
}

/** Lê "3, 5-8" -> racks 2, 4, 5, 6, 7 (base 0). */
inline juce::Array<int> parseRacks (const juce::String& text, int count)
{
    juce::Array<int> out;
    for (auto part : juce::StringArray::fromTokens (text.replaceCharacter (';', ','), ",", ""))
    {
        part = part.trim();
        if (part.isEmpty()) continue;
        int a = part.upToFirstOccurrenceOf ("-", false, false).trim().getIntValue();
        int b = part.contains ("-") ? part.fromFirstOccurrenceOf ("-", false, false).trim().getIntValue() : a;
        if (b < a) std::swap (a, b);
        for (int i = juce::jmax (1, a); i <= juce::jmin (count, b); ++i)
            out.addIfNotAlreadyThere (i - 1);
    }
    return out;
}

/** Janela COLAR ESCOLHENDO: marca o que colar e em quais racks. */
class PasteDialog : public juce::Component
{
public:
    PasteDialog (UIHost& h, int targetRack) : host (h)
    {
        const int src = host.show.rackClipboardSource();
        title.setText ("Copiado do rack " + juce::String (src + 1) + "  " + host.show.rackClipboard["name"].toString()
                       + ".  Marque o que colar:", juce::dontSendNotification);
        title.setFont (uiFont (15.0f, true));
        addAndMakeVisible (title);

        for (int i = 0; i < CopyItem::NumItems; ++i)
        {
            auto* t = toggles.add (new juce::ToggleButton (itemName (host.show, i)));
            t->setToggleState ((lastItems & (1u << i)) != 0, juce::dontSendNotification);
            addAndMakeVisible (t);
        }
        auto setAll = [this] (juce::uint32 mask)
        {
            for (int i = 0; i < toggles.size(); ++i)
                toggles[i]->setToggleState ((mask & (1u << i)) != 0, juce::dontSendNotification);
        };
        allBtn.onClick     = [setAll] { setAll (CopyItem::everything); };
        pluginsBtn.onClick = [setAll] { setAll (CopyItem::allPlugins); };
        noneBtn.onClick    = [setAll] { setAll (0); };
        allBtn.setTooltip ("Plugins, ganhos, automix, mute, ON e grupos (sem nome, cor e patch)");
        for (auto* b : { &allBtn, &pluginsBtn, &noneBtn, &okBtn, &cancelBtn })
            addAndMakeVisible (b);

        targetsLabel.setText ("Colar nos racks (ex.: 3, 5-8):", juce::dontSendNotification);
        addAndMakeVisible (targetsLabel);
        targets.setText (juce::String (targetRack + 1), false);
        targets.setFont (uiFont (15.0f));
        addAndMakeVisible (targets);

        okBtn.setColour (juce::TextButton::buttonColourId, Colours::accent);
        okBtn.onClick = [this] { paste(); };
        cancelBtn.onClick = [this] { close(); };
        setSize (560, 470);
    }

    void paint (juce::Graphics& g) override { g.fillAll (Colours::panel); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        title.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        auto cols = r.removeFromTop (10 * 26);
        auto left = cols.removeFromLeft (cols.getWidth() / 2), right = cols;
        for (int i = 0; i < toggles.size(); ++i)   // plugins na esquerda, o resto na direita
            toggles[i]->setBounds ((i < slotsPerRack ? left : right).removeFromTop (26));
        r.removeFromTop (8);
        auto quick = r.removeFromTop (28);
        allBtn.setBounds (quick.removeFromLeft (140)); quick.removeFromLeft (8);
        pluginsBtn.setBounds (quick.removeFromLeft (140)); quick.removeFromLeft (8);
        noneBtn.setBounds (quick.removeFromLeft (90));
        r.removeFromTop (12);
        auto tr = r.removeFromTop (28);
        targetsLabel.setBounds (tr.removeFromLeft (230));
        targets.setBounds (tr);
        auto bottom = getLocalBounds().reduced (14).removeFromBottom (32);
        cancelBtn.setBounds (bottom.removeFromRight (120));
        bottom.removeFromRight (10);
        okBtn.setBounds (bottom.removeFromRight (120));
    }

    static inline juce::uint32 lastItems = CopyItem::everything;

private:
    void paste()
    {
        juce::uint32 items = 0;
        for (int i = 0; i < toggles.size(); ++i)
            if (toggles[i]->getToggleState()) items |= 1u << i;
        const auto racks = parseRacks (targets.getText(), maxRacks);
        if (items == 0 || racks.isEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Colar",
                                                    items == 0 ? "Marque pelo menos um item." : "Escreva o número de pelo menos um rack."_t);
            return;
        }
        lastItems = items;
        for (int r : racks)
            host.show.pasteRack (r, items);
        host.refreshAll();
        close();
    }

    void close()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    }

    UIHost& host;
    juce::Label title, targetsLabel;
    juce::OwnedArray<juce::ToggleButton> toggles;
    juce::TextButton allBtn { "Tudo" }, pluginsBtn { "Só os plugins"_t }, noneBtn { "Nada" },
                     okBtn { "COLAR" }, cancelBtn { "Cancelar" };
    juce::TextEditor targets;
};

inline void showPasteDialog (UIHost& host, int rack)
{
    if (! host.show.hasRackClipboard()) return;
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new PasteDialog (host, rack));
    o.dialogTitle = "Colar rack";
    o.dialogBackgroundColour = Colours::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

/** Ids usados: base .. base + 10 + CopyItem::NumItems. */
inline void addMenuItems (juce::PopupMenu& m, UIHost& host, int rack, int base)
{
    auto& show = host.show;
    const bool has = show.hasRackClipboard() && ! host.isLocked();
    m.addItem (base, "Copiar rack");
    juce::String from;
    if (has)
        from = "  (do rack " + juce::String (show.rackClipboardSource() + 1) + " " + show.rackClipboard["name"].toString() + ")";
    m.addItem (base + 1, "Colar tudo" + from, has);
    juce::PopupMenu only;
    if (has)
    {
        only.addItem (base + 2, "Todos os plugins (com os ajustes)");
        only.addSeparator();
        for (int i = 0; i < CopyItem::NumItems; ++i)
        {
            if (i == CopyItem::InGain) only.addSeparator();
            only.addItem (base + 10 + i, itemName (show, i));
        }
    }
    m.addSubMenu ("Colar só..."_t, only, has);
    m.addItem (base + 3, "Colar escolhendo (vários itens e racks)..."_t, has);
    juce::ignoreUnused (rack);
}

/** Trata o item escolhido. Devolve true se era um item de copiar/colar. */
inline bool handleMenuResult (UIHost& host, int rack, int res, int base)
{
    auto& show = host.show;
    if (res == base)                    show.copyRackToClipboard (rack);
    else if (res == base + 1)           show.pasteRack (rack, CopyItem::everything);
    else if (res == base + 2)           show.pasteRack (rack, CopyItem::allPlugins);
    else if (res == base + 3)           showPasteDialog (host, rack);
    else if (res >= base + 10 && res < base + 10 + CopyItem::NumItems)
                                        show.pasteRack (rack, 1u << (res - base - 10));
    else return false;
    host.refreshAll();
    return true;
}

} // namespace RackCopy
} // namespace mav
