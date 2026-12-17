// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Panels.h"
#include "OverviewPage.h"
#include "RackPage.h"
#include "ShowPage.h"
#include "PatchPage.h"
#include "SetupPage.h"
#include <map>
#include <set>

namespace mav
{

class PhoneRemote;

class PluginWindow;

/** Plugin embutido no meio da página RACK.
    É uma janela nativa filha da janela principal: o Windows/macOS corta o plugin na borda dela,
    então ele nunca passa por cima das outras colunas, em qualquer tamanho de monitor.
    Plugin redimensionável encolhe até caber; se ainda for maior, aparece barra de rolagem. */
class EmbeddedEditor : public juce::Component, private juce::ComponentListener
{
public:
    EmbeddedEditor();
    ~EmbeddedEditor() override { clear(); }
    void show (juce::AudioProcessor&);
    void clear();
    juce::AudioProcessor* processor = nullptr;
    juce::Component* getEditor() const { return editor.get(); }
    void resized() override { layout(); }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff111113)); }
    /** Plugin está dentro da moldura (cabe inteiro, ou dá para rolar). */
    bool fits() const { return editor == nullptr || isOnDesktop(); }
    bool fitsWithoutScroll() const { return editor == nullptr || (editor->getWidth() <= getWidth() && editor->getHeight() <= getHeight()); }
    juce::String describe() const
    {
        return editor == nullptr ? juce::String ("-") : juce::String (editor->getWidth()) + "x" + juce::String (editor->getHeight())
               + " (original " + juce::String (naturalW) + "x" + juce::String (naturalH) + ") em " + juce::String (getWidth()) + "x" + juce::String (getHeight())
               + (fitsWithoutScroll() ? juce::String() : juce::String (", com rolagem"));
    }
private:
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override;
    void layout();
    juce::Viewport viewport;
    juce::Component holder;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    int naturalW = 0, naturalH = 0;   // tamanho que o plugin quer
    bool inLayout = false;
};

class MainComponent : public juce::Component,
                      public UIHost,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    MainComponent (RackEngine&, Show&, juce::ApplicationProperties&, ProfileLibrary&);
    ~MainComponent() override;

    static constexpr int designW = 1920, designH = 1050;
    static constexpr int maxDesignH = 1440;   // até 4:3; mais alto que isso centraliza

    void saveSettings();
    void runSelfTest();
    void loadStartupShow();

    // UIHost
    void openPlugin (int rack, int slot) override;
    void togglePlugin (int rack, int slot) override;
    void showPlugin (int rack, int slot) override;
    bool isPluginOpen (int rack, int slot) const override;
    juce::Component* remotePluginEditor (int rack, int slot, bool open) override;
    void remotePluginClose (int rack, int slot) override;
    void closeAllPlugins() override;
    void pluginMenu (int rack, int slot, juce::Component* anchor) override;
    void rackMenu (int rack, juce::Component* anchor) override;
    void ioMenu (int rack, bool input, bool b, juce::Component* anchor) override;
    void selectRack (int rack) override;
    void goToPage (Page) override;
    bool isLocked() const override { return locked && (UIHost::settings.lockLive || UIHost::settings.lockUnattended); }
    bool lockEngaged() const override { return locked; }
    void applySettings() override;
    void refreshAll() override;
    void showPluginManager() override;
    void autoRoute() override;
    void fileMenu (juce::Component* anchor) override;
    void setLocked (bool) override;
    Page getPage() const override { return page; }
    void runUserKey (int key) override;
    void learnMidi (int key) override;
    void learnKey (int key) override;
    PluginCatalog& getCatalog() override { return *catalog; }
    void saveShow() override;
    void saveShowAs() override;
    void openShow() override;
    void importSuperRack() override;
    void checkForUpdates (bool manual);
    void showPhoneRemote();   // MENU > Controle pelo celular / tablet
    juce::String runSuperRackImport (const juce::File&, bool background);   // devolve o relatório
    void loadShow (const juce::File&) override;
    void newShowAsk() override;
    void clearShowAsk() override;
    void historyMenu (juce::Component*) override;
    juce::File getShowsFolder() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void handleMidi (const juce::MidiMessage&);
    void closePluginWindow (int rack, int slot);
    std::set<int> remoteOpened;   // janelas de plugin abertas pelo controle remoto
    void updateEmbeddedEditor();
    void captureThumb (juce::AudioProcessor*, int rack, int slot);
    void layoutCanvas (int height);
    int canvasH = 0, forcedCanvasH = 0;
    void insertFromMenu (int rack, int slot, const juce::PluginDescription&);
    void insertFromCatalog (int rack, int slot, int entryIndex);
    void openCatalogEntry (int rack, int slot, int entryIndex);


    juce::Component canvas;
    juce::TooltipWindow tooltipWindow { this, 600 };   // dicas ao parar o mouse em cima dos botões
    TopBar topBar;
    SidePanel sidePanel;
    OverviewPage overview1, overview2;
    RackPage rackPage;
    ShowPage showPage;
    PatchPage patchPage;
    SetupPage setupPage;

    Page page = Page::Overview1;
    bool locked = false;
    bool selfTesting = false;
    juce::String soloDeviceApplied;
    juce::Logger* appLogger = nullptr;
    int ticks = 0;
    juce::Array<juce::PluginDescription> menuTypes;

    std::map<int, std::unique_ptr<PluginWindow>> pluginWindows;
    EmbeddedEditor embedded;
    int embeddedRack = -1, embeddedSlot = -1;
    std::unique_ptr<juce::DocumentWindow> pluginManagerWindow, phoneRemoteWindow;
    std::unique_ptr<PhoneRemote> phoneRemote;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<PluginCatalog> catalog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace mav
