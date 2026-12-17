// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "ShowPage.h"

namespace mav
{

static constexpr int leftW = 150;

namespace SP
{
    const juce::Colour panel { 0xff19191b }, label { 0xffe8e8ec };
    const juce::Colour offBorder { 0xffc7c7cb }, offText { 0xffd8d8dc };
    const juce::Colour disBg { 0xff1b1b1d }, disBorder { 0xff2a2a2c };
}

//==============================================================================
class ShowPage::SessionModel : public juce::ListBoxModel
{
public:
    explicit SessionModel (ShowPage& p) : page (p) {}
    int getNumRows() override { return page.sessionFiles.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, page.sessionFiles.size())) return;
        const auto f = page.sessionFiles[row];
        const bool current = f == page.host.show.showFile;
        g.fillAll (selected ? Colours::accent.withAlpha (0.30f) : juce::Colours::black);
        g.setColour (current ? Colours::accent : juce::Colour (0xffd8d8dc));
        g.setFont (uiFont (15.0f, current));
        g.drawText (f.getFileNameWithoutExtension(), 10, 0, w - 130, h, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff76767b));
        g.setFont (uiFont (12.0f));
        g.drawText (f.getLastModificationTime().formatted ("%d/%m/%y %H:%M"), w - 120, 0, 112, h, juce::Justification::centredRight);
    }
    void selectedRowsChanged (int) override { page.repaint(); page.sLoad.setEnabled (page.sessionList.getSelectedRow() >= 0); }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (juce::isPositiveAndBelow (row, page.sessionFiles.size()) && ! page.host.isLocked()) page.host.loadShow (page.sessionFiles[row]);
    }
private:
    ShowPage& page;
};

static void styleLeft (Btn& b)
{
    b.offColour = juce::Colour (0xff0b0b0d);
    b.onColour = juce::Colour (0xff1a2350);
    b.border = juce::Colour (0xff85858a);
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.textColour = juce::Colour (0xffd8d8dc);
    b.fontSize = 15.0f;
    b.corner = 1.0f;
}

/** Botão pequeno preto com borda clara (SAVE, STORE, itens do scope...). */
static void styleSmall (Btn& b, float font = 11.0f)
{
    b.offColour = juce::Colours::black;
    b.onColour = juce::Colour (0xff1a2350);
    b.border = SP::offBorder;
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.textColour = SP::offText;
    b.bold = false;
    b.fontSize = font;
    b.corner = 1.0f;
}

static void setAvailable (Btn& b, bool available)
{
    b.setEnabled (available);
    b.offColour = available ? juce::Colours::black : SP::disBg;
    b.border = available ? SP::offBorder : SP::disBorder;
}

static void styleEditor (juce::TextEditor& t)
{
    t.setMultiLine (true, true);
    t.setReturnKeyStartsNewLine (true);
    t.setScrollbarsShown (true);
    t.setFont (uiFont (16.0f));
    t.setColour (juce::TextEditor::backgroundColourId, juce::Colours::black);
    t.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    t.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent.withAlpha (0.5f));
    t.setColour (juce::TextEditor::textColourId, juce::Colour (0xffe8e8ec));
}

//==============================================================================
ShowPage::ShowPage (UIHost& h) : host (h)
{
    // ---- coluna da esquerda ----
    for (auto* b : { &sessionsBtn, &snapshotsBtn, &recallSafeBtn }) { styleLeft (*b); addAndMakeVisible (b); }
    sessionsBtn.onClick = [this] { setMode (0); };
    snapshotsBtn.onClick = [this] { setMode (1); };
    recallSafeBtn.onClick = [this] { setMode (2); };
    recallSafeBtn.setTooltip ("Racks e itens marcados NUNCA mudam no recall de nenhum snapshot"_t);

    // ---- SESSIONS ----
    sessionModel = std::make_unique<SessionModel> (*this);
    sessionList.setModel (sessionModel.get());
    sessionList.setRowHeight (30);
    sessionList.setColour (juce::ListBox::backgroundColourId, juce::Colours::black);
    addChildComponent (sessionList);
    for (auto* b : { &sSave, &sNew, &sLoad, &sClear, &sSaveAs, &sOpen, &sHistory, &sImport }) { styleSmall (*b); addChildComponent (b); }
    sSave.onClick = [this] { host.saveShow(); refreshSessions(); };
    sNew.onClick = [this] { if (! host.isLocked()) host.newShowAsk(); };
    sLoad.onClick = [this]
    {
        const int r = sessionList.getSelectedRow();
        if (! host.isLocked() && juce::isPositiveAndBelow (r, sessionFiles.size())) host.loadShow (sessionFiles[r]);
    };
    sClear.onClick = [this] { if (! host.isLocked()) host.clearShowAsk(); };
    sSaveAs.onClick = [this] { host.saveShowAs(); };
    sOpen.onClick = [this] { if (! host.isLocked()) host.openShow(); };
    sHistory.onClick = [this] { if (! host.isLocked()) host.historyMenu (&sHistory); };
    sImport.onClick = [this] { if (! host.isLocked()) host.importSuperRack(); };
    sImport.setTooltip ("Importar uma cena do SuperRack (.sprk): racks, plugins com os ajustes e snapshots");
    sLoad.setTooltip ("Abrir o show selecionado na lista (ou duplo clique na lista)");
    sClear.setTooltip ("Limpa racks, plugins e snapshots, mantendo o nome do show");
    sHistory.setTooltip ("Voltar para uma cópia do autosave"_t);

    addChildComponent (notes);
    styleEditor (notes);
    notes.setTextToShowWhenEmpty ("Anotações do show (roteiro, músicos, observações...)"_t, juce::Colour (0xff444449));
    notes.onTextChange = [this] { host.show.showNotes = notes.getText(); host.show.markDirty(); };

    // ---- SNAPSHOTS ----
    addChildComponent (list);
    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff141416));

    for (auto* b : { &prevBtn, &nextBtn, &storeBtn, &newBtn, &recallBtn, &midiBtn, &undoBtn, &copyBtn, &insertBtn, &deleteBtn })
    { styleSmall (*b); addChildComponent (b); }
    prevBtn.fontSize = nextBtn.fontSize = 13.0f;

    auto locked = [this] { return host.isLocked(); };
    auto select = [this] (int i)
    {
        if (host.show.snapshots.empty()) return;
        host.selectedSnapshot = juce::jlimit (0, (int) host.show.snapshots.size() - 1, i);
        host.refreshAll();
    };
    prevBtn.onClick = [this, select] { select (selectedIndex() < 0 ? 0 : selectedIndex() - 1); };
    nextBtn.onClick = [this, select] { select (selectedIndex() + 1); };
    prevBtn.setTooltip ("Snapshot anterior (selecionar)");
    nextBtn.setTooltip ("Próximo snapshot (selecionar)"_t);
    recallBtn.onClick = [this] { if (selectedIndex() >= 0) { host.show.recall (selectedIndex()); host.selectedSnapshot = host.show.current; } };
    storeBtn.onClick = [this, locked]
    {
        const int i = selectedIndex();
        if (locked()) return;
        if (i < 0) { host.selectedSnapshot = host.show.storeNew ({}); return; }
        confirm ("STORE", "Gravar o estado atual no snapshot "_t + juce::String (i + 1) + " \"" + host.show.snapshots[(size_t) i].name + "\"?",
                 [this, i] { host.show.store (i); });
    };
    newBtn.onClick = [this, locked]
    {
        if (locked()) return;
        askText ("NEW", "Nome do novo snapshot:", "Snapshot " + juce::String (host.show.snapshots.size() + 1),
                 [this] (const juce::String& n) { host.selectedSnapshot = host.show.storeNew (n); });
    };
    insertBtn.onClick = [this, locked]
    {
        if (locked()) return;
        askText ("INSERT", "Nome do snapshot (inserido acima do selecionado):", "Snapshot " + juce::String (host.show.snapshots.size() + 1),
                 [this] (const juce::String& n) { host.selectedSnapshot = host.show.insertSnapshot (juce::jmax (0, selectedIndex()), n); });
    };
    copyBtn.onClick = [this, locked] { if (! locked() && selectedIndex() >= 0) host.show.duplicateSnapshot (selectedIndex()); };
    copyBtn.setTooltip ("Duplicar o snapshot selecionado");
    deleteBtn.onClick = [this, locked]
    {
        const int i = selectedIndex();
        if (locked() || i < 0) return;
        auto del = [this, i] { host.show.deleteSnapshot (i); host.selectedSnapshot = juce::jmin (i, (int) host.show.snapshots.size() - 1); };
        if (host.settings.warnDeleteSnapshot)
            confirm ("DELETE", "Apagar o snapshot "_t + juce::String (i + 1) + " \"" + host.show.snapshots[(size_t) i].name + "\"?", del);
        else
            del();
    };
    undoBtn.onClick = [this, locked] { if (! locked()) host.show.undo(); };
    midiBtn.setTooltip ("MIDI Program Change: número deste snapshot, canal e liga/desliga"_t);
    midiBtn.onClick = [this, locked]
    {
        if (locked()) return;
        const int i = selectedIndex();
        juce::PopupMenu m, ch;
        if (i >= 0)
            m.addItem (1, "Program Change do snapshot "_t + juce::String (i + 1) + " (atual: " + juce::String (host.show.programFor (i) + 1)
                              + (host.show.snapshots[(size_t) i].midiProgram < 0 ? ", automático)"_t : ")") + "...");
        m.addItem (2, "Receber Program Change", true, host.show.midiPcEnabled);
        ch.addItem (100, "Omni", true, host.show.midiChannel == 0);
        for (int c = 1; c <= 16; ++c) ch.addItem (100 + c, "Canal " + juce::String (c), true, host.show.midiChannel == c);
        m.addSubMenu ("Canal MIDI", ch);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&midiBtn), [this, i] (int r)
        {
            if (r == 1 && i >= 0)
            {
                const auto& s = host.show.snapshots[(size_t) i];
                askText ("MIDI Program Change", "Número do Program Change (1-128) que chama este snapshot.\nVazio = automático (posição na lista)."_t,
                         s.midiProgram >= 0 ? juce::String (s.midiProgram + 1) : juce::String(),
                         [this, i] (const juce::String& t)
                         {
                             if (! juce::isPositiveAndBelow (i, (int) host.show.snapshots.size())) return;
                             host.show.snapshots[(size_t) i].midiProgram = t.isEmpty() ? -1 : juce::jlimit (0, 127, t.getIntValue() - 1);
                             host.show.markDirty();
                         });
            }
            else if (r == 2) { host.show.midiPcEnabled = ! host.show.midiPcEnabled; host.show.markDirty(); }
            else if (r >= 100) { host.show.midiChannel = r - 100; host.show.markDirty(); }
        });
    };

    addChildComponent (hotSnapshots);
    hotSnapshots.setTooltip ("Recall rápido: escolha um snapshot para chamar na hora"_t);
    hotSnapshots.onChange = [this]
    {
        const int id = hotSnapshots.getSelectedId();
        if (id >= 2)
        {
            host.show.recall (id - 2);
            host.selectedSnapshot = host.show.current;
        }
        hotSnapshots.setSelectedId (1, juce::dontSendNotification);
    };

    addChildComponent (snapNotes);
    styleEditor (snapNotes);
    snapNotes.setTextToShowWhenEmpty ("Anotações deste snapshot"_t, juce::Colour (0xff444449));
    snapNotes.onTextChange = [this]
    {
        const int i = selectedIndex();
        if (i < 0) return;
        host.show.snapshots[(size_t) i].notes = snapNotes.getText();
        host.show.markDirty();
        list.repaint();
    };

    // ---- SCOPE / RECALL SAFE: itens ----
    auto addItem = [this] (const juce::String& text, int item)
    {
        auto b = std::make_unique<Btn> (text);
        styleSmall (*b, 10.0f);
        b->onColour = Colours::accent;
        b->onText = juce::Colours::black;
        b->onClick = [this, item]
        {
            if (host.isLocked() || ! scopeEditable()) return;
            if (item == SpAll) toggleAll();
            else toggleItem (item);
        };
        addChildComponent (b.get());
        itemBtns.push_back ({ std::move (b), item });
    };
    addItem ("WINDOWS", SpWindows);
    addItem ("AUTOMIX", ScopeItem::Automix);
    addItem ("INPUT GAIN", ScopeItem::InputGain);
    addItem ("RACK", ScopeItem::On);
    addItem ("HOT PLUGIN", SpHot);
    addItem ("ALL/NONE", SpAll);
    addItem ("NAME", ScopeItem::Name);
    addItem ("BPM", SpBpm);
    addItem ("OUTPUT GAIN", ScopeItem::OutputGain);
    addItem ("MUTE", ScopeItem::Mute);
    for (int p = 0; p < slotsPerRack; ++p)
        addItem ("PLUGIN " + juce::String (p + 1), ScopeItem::Plugin1 + p);

    for (int i = 0; i < 128; ++i)
    {
        auto* b = rackBtns.add (new Btn (juce::String (i + 1)));
        styleSmall (*b, 10.0f);
        b->onColour = Colours::accent;
        b->onText = juce::Colours::black;
        b->onClick = [this, i] { if (! host.isLocked() && scopeEditable() && i < host.rackCount()) toggleRack (i); };
        addChildComponent (b);
    }

    setMode (0);
}

ShowPage::~ShowPage()
{
    list.setModel (nullptr);
    sessionList.setModel (nullptr);
}

//==============================================================================
void ShowPage::setMode (int m)
{
    mode = m;
    const bool ses = m == 0, snap = m == 1, safe = m == 2;
    for (auto* c : std::initializer_list<juce::Component*> { &sessionList, &notes, &sSave, &sNew, &sLoad, &sClear, &sSaveAs, &sOpen, &sHistory, &sImport })
        c->setVisible (ses);
    for (auto* c : std::initializer_list<juce::Component*> { &list, &prevBtn, &nextBtn, &storeBtn, &newBtn, &recallBtn, &midiBtn,
                                                              &undoBtn, &copyBtn, &insertBtn, &deleteBtn, &hotSnapshots, &snapNotes })
        c->setVisible (snap);
    for (auto& ib : itemBtns) ib.btn->setVisible (snap || safe);
    for (auto* b : rackBtns) b->setVisible (snap || safe);
    templateItems = safe ? 0 : ScopeItem::all;
    if (ses) refreshSessions();
    resized();
    refresh();
}

void ShowPage::refreshSessions()
{
    const auto selected = juce::isPositiveAndBelow (sessionList.getSelectedRow(), sessionFiles.size()) ? sessionFiles[sessionList.getSelectedRow()] : juce::File();
    sessionFiles = host.getShowsFolder().findChildFiles (juce::File::findFiles, false, "*.mavshow");
    if (host.show.showFile.existsAsFile() && ! sessionFiles.contains (host.show.showFile))
        sessionFiles.add (host.show.showFile);
    std::sort (sessionFiles.begin(), sessionFiles.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getLastModificationTime() > b.getLastModificationTime(); });
    sessionList.updateContent();
    const int idx = sessionFiles.indexOf (selected);
    if (idx >= 0) sessionList.selectRow (idx, true, true);
    else sessionList.deselectAllRows();
    sLoad.setEnabled (sessionList.getSelectedRow() >= 0);
    sessionList.repaint();
}

juce::String ShowPage::detailsText() const
{
    auto& sh = host.show;
    int usedRacks = 0, plugins = 0;
    for (int i = 0; i < maxRacks; ++i)
    {
        auto& r = host.engine.getRack (i);
        usedRacks += r.used.load() ? 1 : 0;
        plugins += r.countPlugins();
    }
    juce::String t;
    t << "Show atual:  " << sh.showName << (sh.edited ? "   (editado)" : "") << "\n"
      << "Arquivo:  " << (sh.showFile == juce::File() ? juce::String ("(ainda não salvo)"_t) : sh.showFile.getFullPathName()) << "\n"
      << "Snapshots: " << (int) sh.snapshots.size() << "     Racks usados: " << usedRacks << "     Plugins: " << plugins
      << "     BPM: " << juce::String (host.engine.getBpm(), 1) << "\n";
    const int r = sessionList.getSelectedRow();
    if (juce::isPositiveAndBelow (r, sessionFiles.size()))
    {
        const auto f = sessionFiles[r];
        t << "Selecionado:  " << f.getFileNameWithoutExtension() << "   |   salvo em "
          << f.getLastModificationTime().formatted ("%d/%m/%Y %H:%M") << "   |   " << juce::File::descriptionOfSizeInBytes (f.getSize());
    }
    else
        t << "Autosave a cada alteração (3 s) e histórico a cada 5 min."_t;
    return t;
}

//==============================================================================
int ShowPage::selectedIndex() const
{
    const int i = host.selectedSnapshot >= 0 ? host.selectedSnapshot : host.show.current;
    return juce::isPositiveAndBelow (i, (int) host.show.snapshots.size()) ? i : -1;
}

int ShowPage::getNumRows() { return (int) host.show.snapshots.size(); }

void ShowPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) host.show.snapshots.size())) return;
    const auto& s = host.show.snapshots[(size_t) row];
    const bool cur = row == host.show.current;
    g.fillAll (selected ? Colours::accent.withAlpha (0.30f) : juce::Colour (0xff141416));
    g.setColour (juce::Colour (0xff1f1f21));
    g.drawHorizontalLine (h - 1, 0.0f, (float) w);
    if (cur)
    {
        g.setColour (Colours::on);
        g.fillRect (0, 0, 4, h);
    }
    g.setColour (cur ? Colours::on : SP::label);
    g.setFont (uiFont (14.0f, true));
    g.drawText (juce::String (row + 1).paddedLeft ('0', 3), 10, 0, 40, h, juce::Justification::centredLeft);
    g.setColour (SP::label);
    g.setFont (uiFont (15.0f, cur));
    g.drawText (s.name + (cur && host.show.edited ? "  *" : ""), 54, 0, w - 54 - 60, h, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff76767b));
    g.setFont (uiFont (11.0f));
    g.drawText ("PC " + juce::String (host.show.programFor (row) + 1), w - 58, 0, 52, h, juce::Justification::centredRight);
}

void ShowPage::selectedRowsChanged (int row)
{
    if (row >= 0 && row != host.selectedSnapshot)
    {
        host.selectedSnapshot = row;
        host.refreshAll();
    }
}

void ShowPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    host.selectedSnapshot = row;
    juce::PopupMenu m;
    m.addItem (1, "Recall");
    m.addItem (2, "Store (gravar estado atual)");
    m.addItem (3, "Rename");
    m.addItem (4, "Copy (duplicar)");
    m.addItem (5, "Delete");
    m.addItem (6, "Mover para cima");
    m.addItem (7, "Mover para baixo");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, row] (int r)
    {
        if (r == 1) recallBtn.onClick();
        else if (r == 2) storeBtn.onClick();
        else if (r == 3 && ! host.isLocked())
            askText ("RENAME", "Nome do snapshot:", host.show.snapshots[(size_t) row].name,
                     [this, row] (const juce::String& n) { if (n.isNotEmpty()) host.show.renameSnapshot (row, n); });
        else if (r == 4) copyBtn.onClick();
        else if (r == 5) deleteBtn.onClick();
        else if (r == 6 && ! host.isLocked() && row > 0) { host.show.moveSnapshot (row, -1); host.selectedSnapshot = row - 1; }
        else if (r == 7 && ! host.isLocked()) { host.show.moveSnapshot (row, 1); host.selectedSnapshot = juce::jmin (row + 1, (int) host.show.snapshots.size() - 1); }
    });
}

void ShowPage::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    host.show.recall (row);
    host.selectedSnapshot = host.show.current;
}

//==============================================================================
// SCOPE / RECALL SAFE
// Cada rack guarda os itens dele (máscara). Na tela: rack aceso = rack com algum item;
// item aceso = marcado nos racks acesos. Mexer num item muda todos os racks acesos.
bool ShowPage::scopeEditable() const { return mode == 2 || (mode == 1 && selectedIndex() >= 0); }

juce::uint16* ShowPage::rackMask (int rack) const
{
    if (! juce::isPositiveAndBelow (rack, maxRacks)) return nullptr;
    if (mode == 2) return &host.show.recallSafe[(size_t) rack];
    const int i = selectedIndex();
    if (mode == 1 && i >= 0) return &host.show.snapshots[(size_t) i].scope[(size_t) rack];
    return nullptr;
}

bool* ShowPage::specialFlag (int sp) const
{
    auto& sh = host.show;
    if (mode == 2)
        return sp == SpWindows ? &sh.safeWindows : sp == SpBpm ? &sh.safeBpm : &sh.safeHot;
    const int i = selectedIndex();
    if (mode != 1 || i < 0) return nullptr;
    auto& s = sh.snapshots[(size_t) i];
    return sp == SpWindows ? &s.scopeWindows : sp == SpBpm ? &s.scopeBpm : &s.scopeHot;
}

juce::uint16 ShowPage::currentItems() const
{
    juce::uint16 u = 0;
    bool any = false;
    for (int r = 0; r < maxRacks; ++r)
        if (auto* m = rackMask (r); m != nullptr && *m != 0) { u = (juce::uint16) (u | *m); any = true; }
    return any ? u : templateItems;
}

bool ShowPage::itemOn (int item) const
{
    if (item >= SpWindows && item <= SpHot) { auto* f = specialFlag (item); return f != nullptr && *f; }
    if (item == SpAll) return false;
    return (currentItems() & (1u << item)) != 0;
}

void ShowPage::toggleItem (int item)
{
    if (item >= SpWindows && item <= SpHot)
    {
        if (auto* f = specialFlag (item)) *f = ! *f;
        scopeChanged();
        return;
    }
    const bool set = ! itemOn (item);
    const auto bit = (juce::uint16) (1u << item);
    templateItems = (juce::uint16) (set ? (templateItems | bit) : (templateItems & ~bit));
    for (int r = 0; r < maxRacks; ++r)
        if (auto* m = rackMask (r); m != nullptr && *m != 0)
        {
            const auto nm = (juce::uint16) (set ? (*m | bit) : (*m & ~bit));
            if (nm != 0) *m = nm;   // o rack continua marcado mesmo sem itens; tira só pelo botão do rack
        }
    scopeChanged();
}

void ShowPage::toggleRack (int rack)
{
    auto* m = rackMask (rack);
    if (m == nullptr) return;
    if (*m != 0) *m = 0;
    else
    {
        auto items = currentItems();
        if (items == 0) items = ScopeItem::all;
        *m = items;
    }
    scopeChanged();
}

void ShowPage::toggleAll()
{
    bool anyOn = false;
    for (int r = 0; r < maxRacks; ++r) if (auto* m = rackMask (r); m != nullptr && *m != 0) anyOn = true;
    for (int r = 0; r < maxRacks; ++r) if (auto* m = rackMask (r)) *m = anyOn ? 0 : ScopeItem::all;
    for (int sp = SpWindows; sp <= SpHot; ++sp) if (auto* f = specialFlag (sp)) *f = ! anyOn;
    templateItems = anyOn ? 0 : ScopeItem::all;
    scopeChanged();
}

void ShowPage::scopeChanged()
{
    host.show.markDirty();
    refresh();
}

//==============================================================================
void ShowPage::refresh()
{
    sessionsBtn.setOn (mode == 0);
    snapshotsBtn.setOn (mode == 1);
    recallSafeBtn.setOn (mode == 2);

    if (mode == 0)
    {
        if (! notes.hasKeyboardFocus (true) && notes.getText() != host.show.showNotes)
            notes.setText (host.show.showNotes, juce::dontSendNotification);
        refreshSessions();
        repaint();
        return;
    }

    const int sel = selectedIndex();
    if (mode == 1)
    {
        list.updateContent();
        if (sel >= 0 && list.getSelectedRow() != sel) list.selectRow (sel, true, true);
        if (sel < 0) list.deselectAllRows();
        list.repaint();

        const bool has = sel >= 0;
        setAvailable (recallBtn, has);
        setAvailable (midiBtn, true);
        setAvailable (copyBtn, has);
        setAvailable (insertBtn, true);
        setAvailable (deleteBtn, has);
        setAvailable (undoBtn, host.show.canUndo());
        setAvailable (prevBtn, ! host.show.snapshots.empty());
        setAvailable (nextBtn, ! host.show.snapshots.empty());

        hotSnapshots.clear (juce::dontSendNotification);
        hotSnapshots.addItem ("None", 1);
        for (int i = 0; i < (int) host.show.snapshots.size(); ++i)
            hotSnapshots.addItem (juce::String (i + 1) + "  " + host.show.snapshots[(size_t) i].name, i + 2);
        hotSnapshots.setSelectedId (1, juce::dontSendNotification);

        const auto txt = has ? host.show.snapshots[(size_t) sel].notes : juce::String();
        snapNotes.setEnabled (has);
        if (! snapNotes.hasKeyboardFocus (true) && snapNotes.getText() != txt)
            snapNotes.setText (txt, juce::dontSendNotification);
    }

    const bool editable = scopeEditable();
    for (auto& ib : itemBtns)
    {
        setAvailable (*ib.btn, editable);
        ib.btn->setOn (editable && itemOn (ib.item));
        if (ib.item >= ScopeItem::Plugin1 && ib.item < ScopeItem::NumItems)
            ib.btn->setTooltip ("Slot " + juce::String (ib.item - ScopeItem::Plugin1 + 1) + " dos racks marcados");
    }
    for (int i = 0; i < rackBtns.size(); ++i)
    {
        auto* b = rackBtns[i];
        const bool real = i < host.rackCount();
        setAvailable (*b, editable && real);
        auto* m = rackMask (i);
        b->setOn (editable && real && m != nullptr && *m != 0);
        if (real)
        {
            auto& R = host.engine.getRack (i);
            b->textColour = R.used.load() ? SP::offText : SP::offText.withAlpha (0.5f);
            b->setTooltip (juce::String (i + 1) + "  " + R.name);
        }
    }
    repaint();
}

//==============================================================================
void ShowPage::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);
    g.setColour (juce::Colour (0xff0e0e10));
    fillCard (g, 0, 0, leftW - 4, getHeight());
    g.setColour (juce::Colour (0xff2b2b2d));
    drawCard (g, 0, 0, leftW - 4, getHeight());
    drawCard (g, leftW, 0, getWidth() - leftW, getHeight());

    g.setColour (SP::panel);
    fillCard (g, leftPanel);

    if (mode == 0)
    {
        for (auto r : { notesPanel, detailsPanel }) { g.setColour (SP::panel); fillCard (g, r); }
        g.setColour (SP::label);
        g.setFont (uiFont (22.0f));
        g.drawText ("SESSIONS", leftPanel.getX(), 82, leftPanel.getWidth(), 30, juce::Justification::centred);
        g.drawText ("NOTES", notesPanel.getX() + 45, notesBox.getY() - 2, 120, 34, juce::Justification::centredLeft);
        g.drawText ("DETAILS", detailsPanel.getX() + 45, detailsBox.getY() + 2, 120, 34, juce::Justification::centredLeft);
        g.setColour (juce::Colours::black);
        fillCard (g, notesBox, 10.0f);
        fillCard (g, detailsBox, 10.0f);
        g.setColour (juce::Colour (0xffc8c8cc));
        g.setFont (uiFont (15.0f));
        g.drawFittedText (detailsText(), detailsBox.reduced (16, 12), juce::Justification::topLeft, 8, 1.0f);
        return;
    }

    g.setColour (SP::panel);
    fillCard (g, scopePanel);
    fillCard (g, snapNotesPanel);

    g.setColour (SP::label);
    g.setFont (uiFont (22.0f));
    g.drawText (mode == 2 ? "RECALL SAFE" : "SCOPE", scopePanel.getX() + 45, 80, 200, 30, juce::Justification::centredLeft);

    // barra "RACKS" em pé
    g.setColour (juce::Colour (0xff2a2a2c));
    fillCard (g, racksBar, 8.0f);
    {
        const auto mid = racksBar.withSizeKeepingCentre (racksBar.getWidth(), 76);
        g.setColour (SP::panel);
        g.fillRect (mid);
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, (float) mid.getCentreX(), (float) mid.getCentreY()));
        g.setColour (SP::label);
        g.setFont (uiFont (16.0f));
        g.drawText ("RACKS", mid.getCentreX() - 38, mid.getCentreY() - 10, 76, 20, juce::Justification::centred);
    }

    if (mode == 1)
    {
        g.setColour (SP::label);
        g.setFont (uiFont (22.0f));
        g.drawText ("SNAPSHOTS", leftPanel.getX() + 100, 80, leftPanel.getWidth() - 200, 30, juce::Justification::centred);
        // moldura da lista
        g.setColour (juce::Colours::black);
        fillCard (g, 189, 250, 432, 627, 10.0f);
        g.setFont (uiFont (16.0f));
        g.setColour (SP::label);
        g.drawText ("HOT SNAPSHOTS", 230, 894, 160, 27, juce::Justification::centredRight);

        g.setFont (uiFont (22.0f));
        g.drawText ("NOTES", snapNotesPanel.getX() + 45, snapNotesBox.getY() + 2, 120, 34, juce::Justification::centredLeft);
        g.setColour (juce::Colours::black);
        fillCard (g, snapNotesBox, 10.0f);
        if (selectedIndex() < 0)
        {
            g.setColour (juce::Colour (0xff76767b));
            g.setFont (uiFont (14.0f));
            g.drawText ("Selecione um snapshot na lista para editar o SCOPE e as notas."_t, scopePanel.getX() + 45, 112, 600, 24, juce::Justification::centredLeft);
        }
    }

}

void ShowPage::resized()
{
    sessionsBtn.setBounds (12, 42, 120, 68);
    snapshotsBtn.setBounds (12, 128, 120, 68);
    recallSafeBtn.setBounds (12, 214, 120, 68);

    leftPanel = { 163, 33, 485, getHeight() - 33 };

    // ---- SESSIONS ----
    notesPanel = { 662, 33, getWidth() - 662 - 10, 657 };
    detailsPanel = { 662, 706, getWidth() - 662 - 10, getHeight() - 706 };
    notesBox = { 815, 84, notesPanel.getRight() - 815 - 37, 570 };
    detailsBox = { 815, 733, notesBox.getWidth(), detailsPanel.getBottom() - 733 - 32 };
    const int bx[] = { 195, 304, 413, 522 };
    sSave.setBounds (bx[0], 140, 93, 28); sNew.setBounds (bx[1], 140, 93, 28); sLoad.setBounds (bx[2], 140, 93, 28); sClear.setBounds (bx[3], 140, 93, 28);
    sSaveAs.setBounds (bx[0], 198, 93, 28); sOpen.setBounds (bx[1], 198, 93, 28); sHistory.setBounds (bx[2], 198, 93, 28); sImport.setBounds (bx[3], 198, 93, 28);
    sessionList.setBounds (189, 250, 432, getHeight() - 250 - 68);
    notes.setBounds (notesBox.reduced (6));

    // ---- SNAPSHOTS ----
    prevBtn.setBounds (bx[0], 78, 93, 28);
    nextBtn.setBounds (bx[3], 78, 93, 28);
    storeBtn.setBounds (bx[0], 139, 93, 27); newBtn.setBounds (bx[1], 139, 93, 27);
    recallBtn.setBounds (bx[2], 139, 93, 27); midiBtn.setBounds (bx[3], 139, 93, 27);
    undoBtn.setBounds (bx[0], 196, 93, 27); copyBtn.setBounds (bx[1], 196, 93, 27);
    insertBtn.setBounds (bx[2], 196, 93, 27); deleteBtn.setBounds (bx[3], 196, 93, 27);
    list.setBounds (200, 261, 410, 605);
    hotSnapshots.setBounds (401, 894, 161, 27);

    scopePanel = { 662, 33, getWidth() - 662 - 10, 657 };
    snapNotesPanel = { 662, 706, getWidth() - 662 - 10, getHeight() - 706 };
    snapNotesBox = { 815, 733, snapNotesPanel.getRight() - 815 - 37, 180 };
    snapNotes.setBounds (snapNotesBox.reduced (6));

    // ---- itens do SCOPE / RECALL SAFE ----
    auto place = [this] (int item, int x, int y)
    {
        for (auto& ib : itemBtns) if (ib.item == item) ib.btn->setBounds (x, y, 105, 27);
    };
    place (SpWindows, 906, 80);  place (ScopeItem::Automix, 1044, 80); place (ScopeItem::InputGain, 1183, 80);
    place (ScopeItem::On, 1321, 80); place (SpHot, 1472, 80);
    place (SpAll, 705, 127); place (ScopeItem::Name, 906, 127); place (SpBpm, 1044, 127);
    place (ScopeItem::OutputGain, 1183, 127); place (ScopeItem::Mute, 1321, 127);
    for (int p = 0; p < slotsPerRack; ++p)
        place (ScopeItem::Plugin1 + p, p < 4 ? 1619 : 1754, 80 + (p % 4) * 47);

    racksBar = { 701, 306, 20, 350 };
    for (int i = 0; i < rackBtns.size(); ++i)
    {
        const int col = i % 16, row = i / 16;
        rackBtns[i]->setBounds (745 + juce::roundToInt (col * 70.4f), 306 + juce::roundToInt (row * 45.4f), 55, 30);
    }
}

} // namespace mav
