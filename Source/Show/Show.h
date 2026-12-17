// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Engine/RackEngine.h"
#include <array>
#include <deque>

namespace mav
{

//==============================================================================
/** Itens de escopo / recall safe por rack (bits de um uint16). */
namespace ScopeItem
{
    enum : int { InputGain = 0, OutputGain, Mute, On, Name, Automix, Plugin1, // Plugin1..Plugin8 = 6..13
                 NumItems = Plugin1 + slotsPerRack };
    constexpr juce::uint16 all = (juce::uint16) ((1u << NumItems) - 1u);
    inline juce::String name (int item)
    {
        static const char* names[] = { "Input Gain", "Output Gain", "Mute", "Rack ON", "Name", "Automix" };
        return item < Plugin1 ? juce::String (names[item]) : "Plugin " + juce::String (item - Plugin1 + 1);
    }
}

/** O que dá para colar de um rack copiado (bits de um uint32). */
namespace CopyItem
{
    enum : int { Plugin1 = 0, // Plugin1..Plugin8 = 0..7
                 InGain = slotsPerRack, OutGain, Automix, Mute, On, Name, Colour, Inputs, Outputs, Groups,
                 NumItems };
    constexpr juce::uint32 allPlugins = (1u << slotsPerRack) - 1u;
    /** "Colar tudo": plugins com ajustes, ganhos, automix, mute, ON e grupos (sem nome, cor e patch). */
    constexpr juce::uint32 everything = allPlugins | (1u << InGain) | (1u << OutGain) | (1u << Automix)
                                      | (1u << Mute) | (1u << On) | (1u << Groups);
    constexpr juce::uint32 all = (1u << NumItems) - 1u;
}

struct HotPlugin { int rack = -1, slot = -1; bool isSet() const { return rack >= 0 && slot >= 0; } };

struct Snapshot
{
    juce::String name { "Snapshot" };
    juce::String notes;
    int midiProgram = -1;            // -1 = automático (posição na lista)
    double bpm = 120.0;
    juce::ValueTree racks { "RACKS" };
    std::array<juce::uint16, maxRacks> scope;
    bool scopeBpm = true, scopeWindows = false, scopeHot = false;
    std::array<HotPlugin, 12> hot;   // hot plugins (usados se scopeHot)
    juce::StringArray windows;       // "rack:slot" das janelas abertas

    Snapshot() { scope.fill (ScopeItem::all); }
    juce::ValueTree toTree() const;
    static Snapshot fromTree (const juce::ValueTree&);
};


enum class KeyAction
{
    None = 0, NextSnapshot, PrevSnapshot, RecallSnapshot, StoreSnapshot, TapTempo,
    NextRack, PrevRack, MuteRack, RackOn, MuteAll, Undo, OpenHotPlugin, CloseAllWindows, GoToPage,
    NumActions
};

juce::String keyActionName (KeyAction);

struct UserKey
{
    KeyAction action = KeyAction::None;
    int param = 0;              // snapshot / rack / hot plugin / página, conforme a ação
    juce::String label;         // texto do botão (vazio = automático)
    juce::String keyPress;      // KeyPress::getTextDescription()
    int midi = -1;              // status | data1 << 8 (nota ou CC)
};

//==============================================================================
/** O show: estado dos racks, snapshots, recall safe, hot plugins, user keys,
    páginas personalizadas e salvamento automático com histórico. Thread de mensagens. */
class Show : public juce::ChangeBroadcaster,
             private juce::Timer
{
public:
    explicit Show (RackEngine&);
    ~Show() override;

    RackEngine& engine;

    //== Snapshots =============================================================
    std::vector<Snapshot> snapshots;
    int current = -1;         // snapshot recarregado por último
    bool edited = false;      // mudou algo depois do recall
    std::array<juce::uint16, maxRacks> recallSafe {};
    bool safeBpm = false, safeWindows = false, safeHot = false;
    int midiChannel = 0;      // 0 = omni, 1..16
    bool midiPcEnabled = true;

    void recall (int index);
    void recallNext()     { if (! snapshots.empty()) recall (juce::jmin ((int) snapshots.size() - 1, current + 1)); }
    void recallPrevious() { if (! snapshots.empty()) recall (juce::jmax (0, current - 1)); }
    void store (int index);                       // grava o estado atual no snapshot
    int storeNew (const juce::String& name);      // cria logo abaixo do atual
    int insertSnapshot (int at, const juce::String& name); // vazio (cópia do estado atual)
    void deleteSnapshot (int index);
    void duplicateSnapshot (int index);
    void moveSnapshot (int index, int delta);
    void renameSnapshot (int index, const juce::String&);
    void copyScope (int fromRack, int toRack);
    int programFor (int index) const { return snapshots[(size_t) index].midiProgram >= 0 ? snapshots[(size_t) index].midiProgram : index; }
    void handleProgramChange (int program);
    bool canUndo() const { return ! undoStack.empty(); }
    void undo();

    std::function<juce::StringArray()> getOpenWindows;           // fornecido pela UI
    std::function<void (const juce::StringArray&)> setOpenWindows;

    //== Racks (aplicam link groups) ==========================================
    void setInGain (int rack, float db);
    void setOutGain (int rack, float db);
    void setMute (int rack, bool);
    void setOn (int rack, bool);
    void setBypass (int rack, int slot, bool);
    void setAutomix (int rack, bool on, int mode, float weightDb);
    void setRackName (int rack, const juce::String&);
    void setRackColour (int rack, juce::Colour);
    void setInput (int rack, bool b, IOSel);
    void setOutput (int rack, bool b, IOSel);
    void touch() { edited = true; markDirty(); }
    void markDirty() { dirty = true; sendChangeMessage(); }
    enum class LinkWhat { Gain, Mute, Plugins };
    juce::Array<int> linkedRacks (int rack, LinkWhat what) const; // inclui o próprio

    juce::ValueTree captureRack (int rack, bool includePlugins = true) const;
    void applyRack (int rack, const juce::ValueTree&, juce::uint16 items, bool applyConfig);
    bool saveRackPreset (int rack, const juce::File&) const;
    bool loadRackPreset (int rack, const juce::File&);
    void copyRack (int from, int to);

    //== Copiar / colar (área de transferência do app) =========================
    juce::ValueTree rackClipboard;    // RACK copiado (com o estado dos plugins no momento da cópia)
    juce::ValueTree pluginClipboard;  // SLOT copiado
    void copyRackToClipboard (int rack);
    bool hasRackClipboard() const { return rackClipboard.isValid(); }
    int rackClipboardSource() const { return (int) rackClipboard.getProperty ("index", -1); }
    /** Nome do plugin copiado num slot do rack da área de transferência (vazio = slot vazio). */
    juce::String clipboardPluginName (int slot) const;
    /** Cola os itens escolhidos (CopyItem) no rack. Dá para desfazer com UNDO. */
    void pasteRack (int to, juce::uint32 items);
    void copyPluginToClipboard (int rack, int slot);
    bool hasPluginClipboard() const { return pluginClipboard.isValid(); }
    juce::String pluginClipboardName() const;
    void pastePlugin (int rack, int slot);

    //== Hot plugins / user keys / páginas =====================================
    std::array<HotPlugin, 12> hotPlugins;
    std::array<UserKey, 16> userKeys;
    std::array<std::array<int, 16>, 4> customPages; // índice do rack (-1 = vazio)
    juce::String showName { "Novo show" };
    juce::String showNotes;   // NOTES da página SHOW
    juce::File showFile;

    //== BPM ===================================================================
    void tapTempo();

    //== Arquivo ===============================================================
    juce::ValueTree toTree() const;
    void fromTree (const juce::ValueTree&);
    bool saveTo (const juce::File&);
    bool loadFrom (const juce::File&);
    void newShow();
    static juce::File autosaveFolder();
    juce::Array<juce::File> getHistory() const;

    juce::String lastError;
    bool autosaveEnabled = true; // desligado no autoteste
    int historyMinutes = 5;      // cópia no histórico a cada N min (0 = não)
    bool historyOnStore = false; // cópia no histórico a cada STORE
    bool recallLocked = false;   // LOCK com SNAPSHOTS: bloqueia recall/store

private:
    void timerCallback() override;
    void pushUndo();
    void syncLinkedPlugins();
    void applyPlugin (int rack, int slot, const juce::ValueTree& slotTree);

    struct UndoState { juce::ValueTree racks; std::vector<Snapshot> snaps; int current; double bpm; };
    std::deque<UndoState> undoStack;

    bool dirty = false;
    int autosaveTicks = 0, historyTicks = 0;
    bool pendingHistory = false;
    juce::Array<double> taps;
};

} // namespace mav
