// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Host.h"
#include "Remote/ConsoleRemote.h"

namespace mav
{

/** Página PATCH, com a coluna da esquerda:
    LATENCY GROUPS (tabela dos grupos + matriz grupo x rack), LINK GROUPS (idem)
    e I/O PATCH (entradas/saídas A e B de cada rack, Auto-Route, nomes da mesa via OSC). */
class PatchPage : public juce::Component
{
public:
    explicit PatchPage (UIHost&);
    ~PatchPage() override;
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

    const ConsoleProfile* currentProfile() const;

    // usados pela tabela e pela matriz dos grupos
    bool linkMode() const { return mode == 1; }
    int groupsShown() const;
    int groupOf (int rack) const;
    void setGroup (int rack, int group);   // 0 = nenhum
    juce::String groupName (int g) const;  // g = 0..15
    static juce::Colour groupColour (int g);
    void showMode (int m) { setMode (m); }

private:
    struct Row;
    class GroupTable;
    class GroupMatrix;
    void fetchNames();
    void setMode (int);

    UIHost& host;
    int mode = 0; // 0 LATENCY GROUPS, 1 LINK GROUPS, 2 I/O PATCH
    Btn latencyBtn { "LATENCY\nGROUPS" }, linkBtn { "LINK\nGROUPS" }, ioBtn { "I/O\nPATCH" };

    // grupos
    Btn clearAllGroups { "CLEAR ALL" }, plusBtn { "+" }, minusBtn { "-" };
    std::unique_ptr<GroupTable> table;
    std::unique_ptr<GroupMatrix> matrix;
    juce::Viewport matrixView;
    juce::Rectangle<int> topLeftPanel, racksPanel;

    // I/O
    juce::ComboBox profileBox;
    Btn autoRouteBtn { "AUTO-ROUTE ALL RACKS", Colours::accent }, keepPlugins { "MANTER PLUGINS", Colours::accent },
        fetchBtn { "NOMES DA MESA (OSC)" }, clearAllBtn { "CLEAR ALL RACKS" }, showUsed { "SÓ RACKS EM USO"_t, Colours::accent };
    juce::TextEditor ipEditor;
    juce::Viewport view;
    juce::Component holder;
    juce::OwnedArray<Row> rows;
    ConsoleRemote remote;
    juce::String status;
};

} // namespace mav
