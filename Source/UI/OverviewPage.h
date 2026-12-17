// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "RackStrip.h"

namespace mav
{

/** Overview 1 e Overview 2: 16 racks em faixas verticais, com a coluna de modos à esquerda
    (RACKS / AUTOMIX, ALL, CUSTOM, camadas 1-16 ... 49-64). Cada overview guarda a sua camada,
    então dá para deixar uma em 1-16 e a outra em 17-32. */
class OverviewPage : public juce::Component
{
public:
    OverviewPage (UIHost&, bool second);
    ~OverviewPage() override;

    void refresh();
    void tick();
    void resized() override;
    void paint (juce::Graphics&) override;
    void showRack (int rack); // muda de camada se preciso

    int layer = 0;       // 0..3 = camadas de 16, 4 = ALL, 5..8 = páginas personalizadas
    int mode = 0;        // 0 RACKS, 1 AUTOMIX, 2 DUCKER, 3 SOLO, 4 ANTI-MIC, 5 BANDA AUTO
    void setMode (int m) { mode = m; updateLayout(); }
    void updateLayout();

private:
    void editCustomPage (int page);
    void valueMenu (Btn& anchor, const juce::StringArray& items, int current, std::function<void (int)> chosen);
    void soloOutMenu();
    class DuckMeter;
    class HelpBubble;
    std::unique_ptr<HelpBubble> help;   // caixinha de explicação dos botões AUTOMIX/DUCKER/SOLO/ANTI-MIC
    juce::Array<int> visibleRacks() const;

    UIHost& host;
    int customPage = 0;
    int afbTicks = 0;  // página personalizada do botão CUSTOM

    Btn racksBtn { "RACKS" }, automixBtn { "AUTOMIX", Colours::automix }, automixEnable { "AUTOMIX\nENABLE", Colours::automix };
    Btn duckerBtn { "DUCKER", Colours::ducker }, soloModeBtn { "SOLO", Colours::solo }, antiBtn { "ANTI-MIC", Colours::antimic };
    Btn amReset { "RESET" };
    Btn dkOn { "DUCKER ON", Colours::ducker }, dkDepth, dkThresh, dkRelease, dkHold;
    std::unique_ptr<DuckMeter> duckMeter;
    Btn soloClear { "CLEAR SOLO", Colours::solo }, soloOutBtn, soloPflBtn, soloLevelBtn;
    Meter soloMeter;
    Btn afbSens, afbMax, afbAllOff { "TODOS OFF" }, afbClearAll { "CLEAR ALL" };
    juce::String afbInfo;
    Btn bandModeBtn { "BANDA AUTO", Colours::bandauto };
    Btn bandOnBtn { "BANDA AUTO", Colours::bandauto }, bandLearnBtn { "APRENDER", Colours::bandauto }, bandClearBtn { "APAGAR REF" };
    juce::String bandInfo;
    int bandLearnSeen = 0, bandTicks = 0;
    juce::OwnedArray<Btn> layerBtns;

public:
    RackStrip* findStripForTest (int rack) { for (auto* s : strips) if (s->isVisible() && s->getRack() == rack) return s; return nullptr; }
private:
    juce::OwnedArray<RackStrip> strips;     // 16 faixas verticais
    juce::OwnedArray<RackStrip> compact;    // 64 compactos (ALL)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OverviewPage)
};

} // namespace mav
