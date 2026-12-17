// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Show/Show.h"
#include "Engine/PluginCatalog.h"
#include "Profiles/ConsoleProfile.h"
#include "Widgets.h"

namespace mav
{

enum class Page { Overview1 = 0, Overview2, Rack, Show, Patch, Setup, NumPages };

/** SETUP > SETTINGS (gravado nas preferências do app, não no show). */
struct AppSettings
{
    int rackCount = 64;                 // CONFIGURATION: 4 / 8 / 16 / 32 / 64
    bool autoScaling = true;            // DISPLAY: desligado = nunca maior que 100%
    int startup = 0;                    // STARTUP SESSION: 0 sessão anterior, 1 vazia
    bool lastState = true;              //   anterior: true = estado mais recente (autosave), false = arquivo salvo
    bool lockLive = true, lockSnapshots = false, lockUnattended = false, lockPassword = false;
    juce::String password;
    float clipThresholdDb = 0.0f;       // METER CLIP
    int clipHoldSec = 2;                // 0 = até clicar no medidor
    bool alignOutputs = false;          // A/B: a saída acompanha a entrada
    bool historyEvery = true; int historyMinutes = 5; bool historyOnStore = false; bool historyWarnings = true;
    bool alignAll = false;              // LATENCY: todos os racks (true) ou por grupos (false)
    float speedOfSound = 343.0f;
    bool warnDeleteSnapshot = true, patchWarnings = true, logging = true;
    int soloOut = -1; bool soloPfl = true; float soloLevelDb = 0.0f;   // SOLO (saída de fone)
    juce::String soloDevice;            // SOLO no fone do computador (saída do Windows); vazio = não usa
    bool soloDeviceChosen = false;

    void load (juce::PropertiesFile& p)
    {
        rackCount = p.getIntValue ("cfgRacks", rackCount);
        autoScaling = p.getBoolValue ("cfgAutoScaling", autoScaling);
        startup = p.getIntValue ("cfgStartup", startup);
        lastState = p.getBoolValue ("cfgLastState", lastState);
        lockLive = p.getBoolValue ("cfgLockLive", lockLive);
        lockSnapshots = p.getBoolValue ("cfgLockSnapshots", lockSnapshots);
        lockUnattended = p.getBoolValue ("cfgLockUnattended", lockUnattended);
        lockPassword = p.getBoolValue ("cfgLockPassword", lockPassword);
        password = p.getValue ("cfgPassword", password);
        clipThresholdDb = (float) p.getDoubleValue ("cfgClipDb", clipThresholdDb);
        clipHoldSec = p.getIntValue ("cfgClipHold", clipHoldSec);
        alignOutputs = p.getBoolValue ("cfgAlignOutputs", alignOutputs);
        historyEvery = p.getBoolValue ("cfgHistoryEvery", historyEvery);
        historyMinutes = p.getIntValue ("cfgHistoryMinutes", historyMinutes);
        historyOnStore = p.getBoolValue ("cfgHistoryOnStore", historyOnStore);
        historyWarnings = p.getBoolValue ("cfgHistoryWarnings", historyWarnings);
        alignAll = p.getBoolValue ("cfgAlignAll", alignAll);
        speedOfSound = (float) p.getDoubleValue ("cfgSpeedOfSound", speedOfSound);
        warnDeleteSnapshot = p.getBoolValue ("cfgWarnDelete", warnDeleteSnapshot);
        patchWarnings = p.getBoolValue ("cfgPatchWarnings", patchWarnings);
        logging = p.getBoolValue ("cfgLogging", logging);
        soloOut = p.getIntValue ("cfgSoloOut", soloOut);
        soloPfl = p.getBoolValue ("cfgSoloPfl", soloPfl);
        soloLevelDb = (float) p.getDoubleValue ("cfgSoloLevel", soloLevelDb);
        soloDeviceChosen = p.containsKey ("cfgSoloDevice");
        soloDevice = p.getValue ("cfgSoloDevice", soloDevice);
        if (rackCount != 4 && rackCount != 8 && rackCount != 16 && rackCount != 32) rackCount = 64;
    }
    void save (juce::PropertiesFile& p) const
    {
        p.setValue ("cfgRacks", rackCount);
        p.setValue ("cfgAutoScaling", autoScaling);
        p.setValue ("cfgStartup", startup);
        p.setValue ("cfgLastState", lastState);
        p.setValue ("cfgLockLive", lockLive);
        p.setValue ("cfgLockSnapshots", lockSnapshots);
        p.setValue ("cfgLockUnattended", lockUnattended);
        p.setValue ("cfgLockPassword", lockPassword);
        p.setValue ("cfgPassword", password);
        p.setValue ("cfgClipDb", clipThresholdDb);
        p.setValue ("cfgClipHold", clipHoldSec);
        p.setValue ("cfgAlignOutputs", alignOutputs);
        p.setValue ("cfgHistoryEvery", historyEvery);
        p.setValue ("cfgHistoryMinutes", historyMinutes);
        p.setValue ("cfgHistoryOnStore", historyOnStore);
        p.setValue ("cfgHistoryWarnings", historyWarnings);
        p.setValue ("cfgAlignAll", alignAll);
        p.setValue ("cfgSpeedOfSound", speedOfSound);
        p.setValue ("cfgWarnDelete", warnDeleteSnapshot);
        p.setValue ("cfgPatchWarnings", patchWarnings);
        p.setValue ("cfgLogging", logging);
        p.setValue ("cfgSoloOut", soloOut);
        p.setValue ("cfgSoloPfl", soloPfl);
        p.setValue ("cfgSoloLevel", soloLevelDb);
        p.setValue ("cfgSoloDevice", soloDevice);
    }
};

/** O que as páginas precisam da janela principal (janelas de plugin, menus, navegação). */
class UIHost
{
public:
    UIHost (RackEngine& e, Show& s, juce::ApplicationProperties& p, ProfileLibrary& pr)
        : engine (e), show (s), props (p), profiles (pr) {}
    virtual ~UIHost() = default;

    RackEngine& engine;
    Show& show;
    juce::ApplicationProperties& props;
    ProfileLibrary& profiles;

    int selectedRack = 0;
    int selectedSlot = 0;
    int selectedSnapshot = -1;
    AppSettings settings;
    juce::String soloDeviceError;          // erro ao abrir o fone do computador (mostrado no OUT do SOLO)
    int rackCount() const { return settings.rackCount; }
    /** Aplica as SETTINGS no motor/show/tela e grava nas preferências. */
    virtual void applySettings() = 0;

    virtual void openPlugin (int rack, int slot) = 0;
    virtual void togglePlugin (int rack, int slot) = 0;
    /** Mostra o plugin embutido na página RACK (padrão). Se já estiver numa janela solta, traz a janela para frente. */
    virtual void showPlugin (int rack, int slot) = 0;
    virtual bool isPluginOpen (int rack, int slot) const = 0;
    /** Controle remoto (espelho do plugin): o editor do plugin que está na tela do PC, numa janela ou embutido
        na página RACK. Com open = true abre a janela do plugin se ele não estiver na tela. */
    virtual juce::Component* remotePluginEditor (int, int, bool) { return nullptr; }
    /** Fecha a janela que o controle remoto abriu (a que o usuário abriu no PC fica). */
    virtual void remotePluginClose (int, int) {}
    virtual void closeAllPlugins() = 0;
    virtual void pluginMenu (int rack, int slot, juce::Component* anchor) = 0;
    virtual void rackMenu (int rack, juce::Component* anchor) = 0;
    virtual void ioMenu (int rack, bool input, bool b, juce::Component* anchor) = 0;
    virtual void selectRack (int rack) = 0;
    virtual void goToPage (Page) = 0;
    virtual bool isLocked() const = 0;      // edição bloqueada (LOCK com LIVE ou UNATTENDED)
    virtual bool lockEngaged() const = 0;   // botão LOCK ligado
    virtual void refreshAll() = 0;
    virtual void showPluginManager() = 0;
    virtual void autoRoute() = 0;
    virtual void fileMenu (juce::Component* anchor) = 0;
    virtual void setLocked (bool) = 0;
    virtual Page getPage() const = 0;
    virtual void runUserKey (int key) = 0;
    virtual PluginCatalog& getCatalog() = 0;
    virtual void learnMidi (int key) = 0;   // próxima mensagem MIDI vira o gatilho da user key
    virtual void learnKey (int key) = 0;    // próxima tecla vira o atalho da user key

    // Sessões (página SHOW)
    virtual void saveShow() = 0;                       // SAVE (sem arquivo = SAVE AS)
    virtual void saveShowAs() = 0;
    virtual void openShow() = 0;                       // OPEN (escolher arquivo)
    virtual void importSuperRack() = 0;                // IMPORTAR cena do SuperRack (.sprk)
    virtual void loadShow (const juce::File&) = 0;     // LOAD (pergunta antes)
    virtual void newShowAsk() = 0;                     // NEW
    virtual void clearShowAsk() = 0;                   // CLEAR (limpa racks e snapshots, mantém o arquivo)
    virtual void historyMenu (juce::Component*) = 0;   // HISTORY (autosave)
    virtual juce::File getShowsFolder() = 0;
    int learningMidi = -1, learningKey = -1;
};

} // namespace mav
