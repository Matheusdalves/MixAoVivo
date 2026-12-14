// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"

namespace mav
{

/** Página SETUP, com a coluna da esquerda:
    AUDIO SETUP (interface de áudio, sample rate, buffer, CONTROLLERS = entradas MIDI) |
    SETTINGS (configurações do app e USER KEY ASSIGNMENTS). */
class SetupPage : public juce::Component
{
public:
    explicit SetupPage (UIHost&);
    ~SetupPage() override;
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void showMode (int m) { setMode (m); }

    /** Caixinha de marcar (ou bolinha, se radio) com o texto à direita. */
    class Tick : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Tick (const juce::String& t, bool isRadio = false, int labelOffset = 44) : text (t), radio (isRadio), labelX (labelOffset) {}
        juce::String text;
        bool radio = false, on = false;
        int labelX = 44;
        std::function<void()> onClick;
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent& e) override { if (isEnabled() && getLocalBounds().contains (e.getPosition()) && onClick) onClick(); }
    };

private:
    void setMode (int);
    void changed();   // grava e aplica as settings
    void deviceMenu();
    void rateMenu();
    void bufferMenu();
    void controllerMenu (int tile);
    void choiceMenu (Btn& anchor, const juce::StringArray& items, int current, std::function<void (int)> chosen);
    void triggerMenu (int key);
    void importKeys();
    void exportKeys();
    void showDiagnostics();
    void setRackCount (int n);
    juce::StringArray controllerIds() const;

    UIHost& host;
    int mode = 0;   // 0 AUDIO SETUP, 1 SETTINGS
    Btn audioBtn { "AUDIO\nSETUP" }, settingsBtn { "SETTINGS" }, quitBtn { "QUIT" };

    // AUDIO SETUP
    Btn deviceBox, panelBtn { "OPEN CONTROL PANEL" }, rateBox, bufferBox;
    juce::OwnedArray<Btn> ctrlTiles;
    std::vector<std::pair<juce::String, juce::String>> deviceItems;   // tipo, nome

    // SETTINGS
    juce::OwnedArray<Tick> rackTicks;
    Tick autoScale { "AUTO SCALING", false, 68 }, prevSession { "PREVIOUS SESSION", true }, lastState { "LAST STATE", false, 41 },
         emptySession { "EMPTY SESSION", true },
         lockLive { "LIVE" }, lockSnap { "SNAPSHOTS", false, 45 }, lockUnatt { "UNATTENDED" }, lockPwd { "PASSWORD", false, 45 },
         alignOut { "ALIGN OUTPUTS TO INPUTS", false, 46 },
         histEvery { "AUTO SAVE EVERY", false, 40 }, histOnStore { "ON SNAPSHOT UPDATE", false, 40 }, histWarn { "SHOW HISTORY WARNINGS", false, 40 },
         alignAll { "ALIGN ALL RACKS AUTOMATICALLY", true, 40 }, alignGroups { "ALIGN BY LATENCY GROUPS", true, 40 },
         warnDel { "WARN BEFORE DELETING SNAPSHOT", false, 40 }, patchWarn { "SHOW PATCH WARNINGS", false, 40 }, logging { "ENABLE LOGGING", false, 40 };
    Btn clipThr, clipHold, scanBtn { "SCAN" }, histMin, logsBtn { "LOGS" }, diagBtn { "DIAGNOSTICS" },
        importBtn { "IMPORT" }, exportBtn { "EXPORT" }, clearKeysBtn { "CLEAR ALL" };
    juce::TextEditor speedEdit;
    juce::OwnedArray<Btn> keyNum, keyTrig, keyAction;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace mav
