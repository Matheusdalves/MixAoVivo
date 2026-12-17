// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"

namespace mav
{

juce::String pageName (Page);
juce::String userKeyLabel (const Show&, const UserKey&);
juce::String midiTriggerName (int midi);
void showUserKeyMenu (UIHost&, int key, juce::Component* anchor);
void showHotPluginMenu (UIHost&, int hot, juce::Component* anchor);

//==============================================================================
/** Barra superior: logo, snapshot atual, recall/store, abas das páginas, BPM/TAP, status, lock e menu. */
class TopBar : public juce::Component
{
public:
    explicit TopBar (UIHost&);
    void refresh();
    void tick();
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    UIHost& host;
    Btn prevBtn { "<" }, nextBtn { ">" }, recallBtn { "RECALL" }, storeBtn { "STORE" }, storeNewBtn { "STORE NEW" }, undoBtn { "UNDO" };
    juce::OwnedArray<Btn> tabs;
    ValueBox bpm;
    Btn tapBtn { "TAP" }, lockBtn { "LOCK", Colours::mute }, menuBtn { "MENU" };
    juce::String cpuText, latText, srText;
    bool midiLed = false;
    int midiHold = 0;
    juce::Rectangle<int> snapArea;

    // Cabeçalho do rack (só na página RACK): < Rack N >  PRESET  Link  Latency
    Btn rackPrev { "<" }, rackNext { ">" }, rackName, presetBtn { "PRESET" }, linkBtn, latBtn;
    void groupMenu (bool latency);
};

//==============================================================================
/** Painel da direita: 12 Hot Plugins e 16 User Keys. */
class SidePanel : public juce::Component
{
public:
    explicit SidePanel (UIHost&);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    UIHost& host;
    juce::OwnedArray<Btn> hot, keys;
};

} // namespace mav
