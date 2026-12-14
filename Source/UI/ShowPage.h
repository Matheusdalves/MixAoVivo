// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"

namespace mav
{

/** Página SHOW, com a coluna da esquerda:
    SESSIONS (arquivos de show, NOTES e DETAILS) |
    SNAPSHOTS (lista + botões, SCOPE do snapshot com grade de racks, NOTES do snapshot) |
    RECALL SAFE (mesma grade, valendo para todos os snapshots). */
class ShowPage : public juce::Component, private juce::ListBoxModel
{
public:
    explicit ShowPage (UIHost&);
    ~ShowPage() override;
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void showMode (int m) { setMode (m); }

private:
    // lista de snapshots
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    int selectedIndex() const;
    void setMode (int);
    void refreshSessions();
    juce::String detailsText() const;

    // SCOPE / RECALL SAFE
    enum Special { SpWindows = 100, SpBpm, SpHot, SpAll };
    bool scopeEditable() const;
    juce::uint16* rackMask (int rack) const;
    bool* specialFlag (int sp) const;
    juce::uint16 currentItems() const;
    bool itemOn (int item) const;
    void toggleItem (int item);
    void toggleRack (int rack);
    void toggleAll();
    void scopeChanged();

    class SessionModel;
    std::unique_ptr<SessionModel> sessionModel;
    UIHost& host;
    int mode = 0;   // 0 SESSIONS, 1 SNAPSHOTS, 2 RECALL SAFE
    Btn sessionsBtn { "SESSIONS" }, snapshotsBtn { "SNAPSHOTS" }, recallSafeBtn { "RECALL\nSAFE" };

    // SESSIONS
    Btn sSave { "SAVE" }, sNew { "NEW" }, sLoad { "LOAD" }, sClear { "CLEAR" }, sSaveAs { "SAVE AS" }, sOpen { "OPEN" }, sHistory { "HISTORY" }, sImport { "SUPERRACK" };
    juce::ListBox sessionList;
    juce::Array<juce::File> sessionFiles;
    juce::TextEditor notes;
    juce::Rectangle<int> leftPanel, notesPanel, detailsPanel, notesBox, detailsBox, scopePanel, snapNotesPanel, snapNotesBox, racksBar;

    // SNAPSHOTS
    Btn prevBtn { "<" }, nextBtn { ">" }, storeBtn { "STORE" }, newBtn { "NEW" }, recallBtn { "RECALL" }, midiBtn { "MIDI" },
        undoBtn { "UNDO" }, copyBtn { "COPY" }, insertBtn { "INSERT" }, deleteBtn { "DELETE" };
    juce::ListBox list;
    juce::ComboBox hotSnapshots;
    juce::TextEditor snapNotes;

    // SCOPE / RECALL SAFE
    struct ItemBtn { std::unique_ptr<Btn> btn; int item; };
    std::vector<ItemBtn> itemBtns;
    juce::OwnedArray<Btn> rackBtns;   // 128 (65-128 desativados: o rack tem 64)
    juce::uint16 templateItems = 0;   // itens marcados quando nenhum rack está marcado
};

} // namespace mav
