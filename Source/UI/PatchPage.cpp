// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "PatchPage.h"
#include "Profiles/AutoRouter.h"

namespace mav
{

static const int colX[] = { 0, 48, 272, 386, 500, 564, 678, 792, 866, 1020, 1174 };

struct PatchPage::Row : public juce::Component
{
    Row (UIHost& h, int r) : host (h), rack (r)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &name, &inA, &inB, &ab, &outA, &outB, &bOn, &lat, &link })
            addAndMakeVisible (c);
        name.just = juce::Justification::centredLeft;
        for (auto* b : { &name, &inA, &inB, &ab, &outA, &outB, &bOn }) b->fontSize = 13.0f;
        lat.addItem ("---", 1);
        link.addItem ("---", 1);
        for (int g = 1; g <= 16; ++g) { lat.addItem ("Latency " + juce::String (g), g + 1); link.addItem ("Link " + juce::String (g), g + 1); }

        auto& R = host.engine.getRack (rack);
        name.onClick = [this, &R]
        {
            if (host.isLocked()) return;
            askText ("Rack " + juce::String (rack + 1), "Nome do rack:", R.name,
                     [this] (const juce::String& n) { if (n.isNotEmpty()) host.show.setRackName (rack, n); });
        };
        name.onRightClick = [this] (const juce::MouseEvent&) { if (! host.isLocked()) host.rackMenu (rack, &name); };
        inA.onClick  = [this] { if (! host.isLocked()) host.ioMenu (rack, true, false, &inA); };
        inB.onClick  = [this] { if (! host.isLocked()) host.ioMenu (rack, true, true, &inB); };
        outA.onClick = [this] { if (! host.isLocked()) host.ioMenu (rack, false, false, &outA); };
        outB.onClick = [this] { if (! host.isLocked()) host.ioMenu (rack, false, true, &outB); };
        ab.onClick = [this, &R]
        {
            if (host.isLocked()) return;
            const int before = R.numChannels();
            R.useInB = ! R.useInB.load();
            if (R.numChannels() != before) host.engine.refreshRackChannels (rack);
            host.show.markDirty();
        };
        bOn.onClick = [this, &R] { if (! host.isLocked()) { R.outBOn = ! R.outBOn.load(); host.show.markDirty(); } };
        lat.onChange = [this, &R] { R.latencyGroup = lat.getSelectedId() - 1; R.used = true; host.engine.updateDelays(); host.show.markDirty(); };
        link.onChange = [this, &R] { R.linkGroup = link.getSelectedId() - 1; R.used = true; host.show.markDirty(); };
    }

    void refresh()
    {
        auto& R = host.engine.getRack (rack);
        name.setButtonText (R.name);
        name.stripe = R.used.load() ? R.colour : juce::Colours::transparentBlack;
        inA.setButtonText (R.getInA().toString());
        inB.setButtonText (R.getInB().toString());
        inA.setOn (! R.useInB.load() && R.getInA().isValid());
        inB.setOn (R.useInB.load() && R.getInB().isValid());
        ab.setButtonText (R.useInB.load() ? "B" : "A");
        ab.setOn (R.useInB.load());
        outA.setButtonText (R.getOutA().toString());
        outB.setButtonText (R.getOutB().toString());
        bOn.setButtonText (R.outBOn.load() ? "ON" : "OFF");
        bOn.setOn (R.outBOn.load());
        lat.setSelectedId (R.latencyGroup + 1, juce::dontSendNotification);
        link.setSelectedId (R.linkGroup + 1, juce::dontSendNotification);
        info = (R.numChannels() == 2 ? "ST" : "M") + juce::String ("  ") + juce::String (R.countPlugins()) + " plug  "
               + juce::String (host.engine.getRackLatency (rack) + R.delaySamples.load()) + " smp";
        setAlpha (R.used.load() ? 1.0f : 0.6f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (rack % 2 ? Colours::strip : Colours::panel);
        g.setColour (Colours::text);
        g.setFont (uiFont (14.0f, true));
        g.drawText (juce::String (rack + 1), 4, 0, 40, getHeight(), juce::Justification::centred);
        g.setColour (Colours::textDim);
        g.setFont (uiFont (12.0f));
        g.drawText (info, colX[10] + 6, 0, getWidth() - colX[10] - 6, getHeight(), juce::Justification::centredLeft);
    }

    void resized() override
    {
        juce::Component* cols[] = { &name, &inA, &inB, &ab, &outA, &outB, &bOn, &lat, &link };
        for (int i = 0; i < 9; ++i)
            cols[i]->setBounds (colX[i + 1], 2, colX[i + 2] - colX[i + 1] - 4, getHeight() - 4);
    }

    UIHost& host;
    const int rack;
    Btn name, inA, inB, ab, outA, outB, bOn;
    juce::ComboBox lat, link;
    juce::String info;
};

//==============================================================================
namespace PG
{
    constexpr int rowH = 25;
    constexpr int tableY = 283;        // primeira linha dos grupos (página)
    constexpr int headerY = 162;       // cabeçalho (números/nomes dos racks)
    constexpr int colW = 25;
    const int tc[] = { 0, 38, 175, 253, 322, 412 }; // ON | nome | Auto | valor | unidade
    const juce::Colour cellBg { 0xff2a2a2b }, cellEdge { 0xff3c3c3e }, label { 0xffe8e9eb }, onCol { 0xff29b6ea };
}

juce::Colour PatchPage::groupColour (int g)
{
    static const juce::uint32 cols[] = { 0xffe8e84a, 0xffd8d8d8, 0xffe8902a, 0xffe03a3a, 0xffc070e0, 0xffe8e8e8, 0xffd8d8d8, 0xffc070e0,
                                         0xff4a7ce8, 0xffb8e86a, 0xff6ae86a, 0xff6ac0a0, 0xff9ad84a, 0xffb04ae8, 0xffd8d8d8, 0xff3a8ac8 };
    return juce::Colour (cols[(size_t) juce::jlimit (0, 15, g)]);
}

int PatchPage::groupsShown() const { return linkMode() ? host.engine.linkGroupsShown : host.engine.latencyGroupsShown; }
int PatchPage::groupOf (int rack) const { auto& r = host.engine.getRack (rack); return linkMode() ? r.linkGroup : r.latencyGroup; }

void PatchPage::setGroup (int rack, int group)
{
    auto& r = host.engine.getRack (rack);
    if (linkMode()) r.linkGroup = group;
    else { r.latencyGroup = group; host.engine.updateDelays(); }
    if (group > 0) r.used = true;
    host.show.markDirty();
    host.refreshAll();
}

juce::String PatchPage::groupName (int g) const
{
    const auto& n = linkMode() ? host.engine.linkGroups[g].name : host.engine.latencyGroups[g].name;
    return n.isNotEmpty() ? n : juce::String (linkMode() ? "Link Group " : "Latency Group ") + juce::String (g + 1);
}

//==============================================================================
/** Tabela da esquerda: ON | nome | Auto | atraso | unidade (latency) ou ON | nome | racks (link). */
class PatchPage::GroupTable : public juce::Component
{
public:
    GroupTable (PatchPage& p, UIHost& h) : page (p), host (h) {}

    void paint (juce::Graphics& g) override
    {
        using namespace PG;
        const int rowsTotal = juce::jmax (26, (getHeight() + rowH - 1) / rowH);
        const bool link = page.linkMode();
        for (int r = 0; r < rowsTotal; ++r)
        {
            const int y = r * rowH;
            for (int c = 0; c < 5; ++c)
            {
                const int x0 = tc[c], x1 = tc[c + 1];
                const bool shaded = c >= 2 && r < page.groupsShown();
                g.setColour (shaded ? juce::Colour (0xff4a4a4c) : cellBg);
                g.fillRect (x0, y, x1 - x0, rowH);
                g.setColour (cellEdge);
                g.drawRect (x0, y, x1 - x0 + 1, rowH + 1, 1);
            }
            if (r >= page.groupsShown()) continue;

            const bool on = link ? host.engine.linkGroups[r].on : host.engine.latencyGroups[r].on;
            g.setFont (uiFont (13.0f));
            g.setColour (on ? onCol : juce::Colour (0xff5a5c60));
            g.drawText (on ? "ON" : "OFF", tc[0], y, tc[1] - tc[0], rowH, juce::Justification::centred);
            g.setColour (on ? groupColour (r) : groupColour (r).withAlpha (0.4f));
            g.drawText (page.groupName (r), tc[1] + 6, y, tc[2] - tc[1] - 8, rowH, juce::Justification::centredLeft);

            g.setColour (label);
            if (! link)
            {
                const auto& lg = host.engine.latencyGroups[r];
                g.drawText (lg.autoAlign ? "Auto" : "Manual", tc[2], y, tc[3] - tc[2], rowH, juce::Justification::centred);
                const char* unitShort[] = { " sam", " ms", " m" };
                const char* unitLong[] = { "Samples", "ms", "Meters" };
                const int u = juce::jlimit (0, 2, lg.units);
                g.drawText (juce::String (lg.amount, u == 0 ? 0 : 1) + unitShort[u], tc[3], y, tc[4] - tc[3], rowH, juce::Justification::centred);
                g.drawText (unitLong[u], tc[4], y, tc[5] - tc[4], rowH, juce::Justification::centred);
            }
            else
            {
                const auto& lg = host.engine.linkGroups[r];
                const bool flags[] = { lg.gain, lg.mute, lg.plugins };
                const char* names[] = { "Gain", "Mute", "Plugins" };
                for (int k = 0; k < 3; ++k)
                {
                    g.setColour (flags[k] ? onCol : juce::Colour (0xff6a6c70));
                    g.drawText (names[k], tc[2 + k], y, tc[3 + k] - tc[2 + k], rowH, juce::Justification::centred);
                }
                int n = 0;
                for (int i = 0; i < maxRacks; ++i) n += host.engine.getRack (i).linkGroup == r + 1 ? 1 : 0;
                if (n > 0)
                {
                    g.setColour (juce::Colour (0xff8a8c90));
                    g.setFont (uiFont (11.0f));
                    g.drawText (juce::String (n), tc[2] - 26, y, 22, rowH, juce::Justification::centredRight);
                }
            }
        }
    }

    int rowAt (juce::Point<int> p) const { return p.y / PG::rowH; }
    int colAt (juce::Point<int> p) const { for (int c = 0; c < 5; ++c) if (p.x < PG::tc[c + 1]) return c; return 4; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int r = rowAt (e.getPosition()), c = colAt (e.getPosition());
        if (r >= page.groupsShown() || host.isLocked()) return;
        dragRow = -1;
        const bool link = page.linkMode();
        if (c == 0)
        {
            if (link) host.engine.linkGroups[r].on = ! host.engine.linkGroups[r].on;
            else { host.engine.latencyGroups[r].on = ! host.engine.latencyGroups[r].on; host.engine.updateDelays(); }
            changed();
        }
        else if (c == 1 && e.mods.isPopupMenu()) rename (r);
        else if (link && c >= 2)
        {
            auto& lg = host.engine.linkGroups[r];
            bool* flags[] = { &lg.gain, &lg.mute, &lg.plugins };
            *flags[c - 2] = ! *flags[c - 2];
            changed();
        }
        else if (! link && c == 2)
        {
            host.engine.latencyGroups[r].autoAlign = ! host.engine.latencyGroups[r].autoAlign;
            host.engine.updateDelays();
            changed();
        }
        else if (! link && c == 3) { dragRow = r; dragStart = host.engine.latencyGroups[r].amount; }
        else if (! link && c == 4)
        {
            auto& lg = host.engine.latencyGroups[r];
            lg.units = (lg.units + 1) % 3;
            host.engine.updateDelays();
            changed();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0) return;
        auto& lg = host.engine.latencyGroups[dragRow];
        const float step = lg.units == 0 ? 1.0f : 0.1f;
        lg.amount = juce::jlimit (0.0f, lg.units == 0 ? 30000.0f : 600.0f, dragStart - (float) e.getDistanceFromDragStartY() * step);
        if (lg.units == 0) lg.amount = std::round (lg.amount);
        host.engine.updateDelays();
        changed();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int r = rowAt (e.getPosition()), c = colAt (e.getPosition());
        if (r >= page.groupsShown() || host.isLocked()) return;
        if (c == 1) rename (r);
        else if (c == 3 && ! page.linkMode())
        {
            auto& lg = host.engine.latencyGroups[r];
            askText (page.groupName (r), "Atraso extra do grupo (" + juce::String (lg.units == 0 ? "amostras" : lg.units == 1 ? "ms" : "metros") + "):",
                     juce::String (lg.amount), [this, r] (const juce::String& t)
                     {
                         auto& g2 = host.engine.latencyGroups[r];
                         g2.amount = juce::jmax (0.0f, t.getFloatValue());
                         host.engine.updateDelays();
                         changed();
                     });
        }
    }

private:
    void rename (int r)
    {
        askText ("Nome do grupo", "Nome:", page.groupName (r), [this, r] (const juce::String& n)
        {
            if (page.linkMode()) host.engine.linkGroups[r].name = n.trim();
            else host.engine.latencyGroups[r].name = n.trim();
            changed();
        });
    }
    void changed() { host.show.markDirty(); host.refreshAll(); }

    PatchPage& page;
    UIHost& host;
    int dragRow = -1;
    float dragStart = 0.0f;
};

//==============================================================================
/** Matriz: colunas = racks (número + nome em pé), linhas = grupos. Clique: põe/tira o rack do grupo. */
class PatchPage::GroupMatrix : public juce::Component
{
public:
    GroupMatrix (PatchPage& p, UIHost& h) : page (p), host (h) { setSize (maxRacks * PG::colW + 2, 900); }

    static constexpr int gridY = PG::tableY - PG::headerY;   // início das linhas dentro da matriz

    void paint (juce::Graphics& g) override
    {
        using namespace PG;
        g.fillAll (juce::Colours::black);
        // cabeçalho
        g.setColour (juce::Colour (0xff232324));
        g.fillRect (0, 0, getWidth(), gridY - 2);
        for (int i = 0; i < maxRacks; ++i)
        {
            const int x = i * colW;
            auto& R = host.engine.getRack (i);
            const bool sel = host.selectedRack == i;
            if (sel)
            {
                g.setColour (Colours::accent);
                g.fillRect (x, 28, colW, gridY - 30);
            }
            g.setColour (cellEdge);
            g.drawVerticalLine (x, 0.0f, (float) getHeight());
            g.setColour (label);
            g.setFont (uiFont (12.0f));
            g.drawText (juce::String (i + 1), x, 4, colW, 20, juce::Justification::centred);
            // nome em pé
            const auto name = R.name.isNotEmpty() ? R.name : "Rack " + juce::String (i + 1);
            juce::Graphics::ScopedSaveState ss (g);
            g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, (float) x + colW * 0.5f, 34.0f));
            g.setColour (sel ? juce::Colours::black : (R.used.load() ? label : label.withAlpha (0.45f)));
            g.setFont (uiFont (12.0f));
            g.drawText (name, (int) (x + colW * 0.5f), 34 - colW / 2, gridY - 40, colW, juce::Justification::centredLeft);
        }
        g.setColour (cellEdge);
        g.drawHorizontalLine (28, 0.0f, (float) getWidth());

        // grade
        const int rowsTotal = juce::jmax (26, (getHeight() - gridY + rowH - 1) / rowH);
        for (int r = 0; r <= rowsTotal; ++r)
            g.drawHorizontalLine (gridY + r * rowH, 0.0f, (float) getWidth());
        for (int i = 0; i < maxRacks; ++i)
        {
            const int grp = page.groupOf (i);
            if (grp > 0 && grp <= page.groupsShown())
            {
                g.setColour (groupColour (grp - 1).withAlpha (0.85f));
                g.fillRect (i * colW + 3, gridY + (grp - 1) * rowH + 3, colW - 5, rowH - 5);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        using namespace PG;
        const int rack = e.x / colW;
        if (! juce::isPositiveAndBelow (rack, maxRacks)) return;
        if (e.y < gridY) { host.selectRack (rack); return; }
        const int grp = (e.y - gridY) / rowH + 1;
        if (host.isLocked() || grp > page.groupsShown()) return;
        page.setGroup (rack, page.groupOf (rack) == grp ? 0 : grp);
    }

private:
    PatchPage& page;
    UIHost& host;
};

//==============================================================================
PatchPage::PatchPage (UIHost& h) : host (h)
{
    auto styleLeft = [] (Btn& b)
    {
        b.offColour = juce::Colour (0xff101011);
        b.onColour = juce::Colour (0xff0c2a3e);
        b.border = juce::Colour (0xff8a8c90);
        b.onBorder = Colours::accent;
        b.onText = Colours::accent;
        b.textColour = juce::Colour (0xffd8dadd);
        b.fontSize = 14.0f;
        b.corner = 1.0f;
    };
    for (auto* b : { &latencyBtn, &linkBtn }) { styleLeft (*b); addAndMakeVisible (b); }
    latencyBtn.onClick = [this] { setMode (0); };
    linkBtn.onClick = [this] { setMode (1); };
    ioBtn.onClick = [this] { setMode (2); };

    auto styleSmall = [] (Btn& b)
    {
        b.offColour = juce::Colours::black;
        b.border = juce::Colour (0xff9a9ca0);
        b.textColour = juce::Colour (0xffd8dadd);
        b.bold = false;
        b.fontSize = 14.0f;
        b.corner = 1.0f;
    };
    for (auto* b : { &clearAllGroups, &plusBtn, &minusBtn }) { styleSmall (*b); addChildComponent (b); }
    plusBtn.fontSize = minusBtn.fontSize = 20.0f;
    clearAllGroups.setTooltip ("Tirar todos os racks de todos os grupos");
    plusBtn.setTooltip ("Mostrar mais um grupo");
    minusBtn.setTooltip ("Esconder o último grupo (os racks dele saem do grupo)"_t);
    clearAllGroups.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("CLEAR ALL", linkMode() ? "Tirar todos os racks dos link groups?" : "Tirar todos os racks dos latency groups?", [this]
        {
            for (int i = 0; i < maxRacks; ++i)
            {
                auto& r = host.engine.getRack (i);
                if (linkMode()) r.linkGroup = 0; else r.latencyGroup = 0;
            }
            host.engine.updateDelays();
            host.show.markDirty();
            host.refreshAll();
        });
    };
    plusBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        auto& n = linkMode() ? host.engine.linkGroupsShown : host.engine.latencyGroupsShown;
        n = juce::jmin (linkMode() ? numLinkGroups : numLatencyGroups, n + 1);
        host.show.markDirty();
        host.refreshAll();
    };
    minusBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        auto& n = linkMode() ? host.engine.linkGroupsShown : host.engine.latencyGroupsShown;
        if (n <= 1) return;
        for (int i = 0; i < maxRacks; ++i)
        {
            auto& r = host.engine.getRack (i);
            if (linkMode() && r.linkGroup == n) r.linkGroup = 0;
            if (! linkMode() && r.latencyGroup == n) r.latencyGroup = 0;
        }
        --n;
        host.engine.updateDelays();
        host.show.markDirty();
        host.refreshAll();
    };
    table = std::make_unique<GroupTable> (*this, host);
    matrix = std::make_unique<GroupMatrix> (*this, host);
    addChildComponent (table.get());
    addChildComponent (matrixView);
    matrixView.setViewedComponent (matrix.get(), false);
    matrixView.setScrollBarsShown (false, true);
    matrixView.setScrollBarThickness (18);

    addChildComponent (profileBox);
    profileBox.addItem ("Detectar pelo nome da interface", 1);
    for (int i = 0; i < (int) host.profiles.getAll().size(); ++i)
        profileBox.addItem (host.profiles.getAll()[(size_t) i].getDisplayName(), i + 2);
    const auto savedId = host.props.getUserSettings()->getValue ("profileId");
    profileBox.setSelectedId (1, juce::dontSendNotification);
    for (int i = 0; i < (int) host.profiles.getAll().size(); ++i)
        if (host.profiles.getAll()[(size_t) i].id == savedId)
            profileBox.setSelectedId (i + 2, juce::dontSendNotification);
    profileBox.onChange = [this]
    {
        const int id = profileBox.getSelectedId();
        host.props.getUserSettings()->setValue ("profileId", id >= 2 ? host.profiles.getAll()[(size_t) id - 2].id : juce::String());
        repaint();
    };

    for (auto* c : std::initializer_list<juce::Component*> { &autoRouteBtn, &keepPlugins, &fetchBtn, &clearAllBtn, &showUsed, &ipEditor, &view })
        addChildComponent (c);
    keepPlugins.setOn (true);
    keepPlugins.onClick = [this] { keepPlugins.setOn (! keepPlugins.isOn()); };
    showUsed.onClick = [this] { showUsed.setOn (! showUsed.isOn()); resized(); };
    autoRouteBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("AUTO-ROUTE ALL RACKS",
                 "Criar um rack por entrada da interface (entrada N -> saída N), com nomes e cores do perfil da mesa?"_t
                 + juce::String (keepPlugins.isOn() ? "\nOs plugins já carregados são mantidos."_t : "\nTODOS os racks serão limpos."_t),
                 [this]
                 {
                     auto res = AutoRouter::apply (host.show, currentProfile(), keepPlugins.isOn());
                     status = juce::String (res.numRacks) + " racks criados (" + res.profileName + ")";
                     host.refreshAll();
                 });
    };
    clearAllBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("CLEAR ALL RACKS", "Limpar TODOS os racks (plugins, nomes e patch)?", [this]
        {
            for (int i = 0; i < maxRacks; ++i) { host.engine.clearRack (i); host.engine.clearLiveTools (i); }
            host.show.touch();
        });
    };
    ipEditor.setText (host.props.getUserSettings()->getValue ("consoleIp").isNotEmpty() ? host.props.getUserSettings()->getValue ("consoleIp") : juce::String ("192.168.1.100"));
    ipEditor.setFont (uiFont (15.0f));
    ipEditor.setJustification (juce::Justification::centred);
    ipEditor.onTextChange = [this] { host.props.getUserSettings()->setValue ("consoleIp", ipEditor.getText().trim()); };
    fetchBtn.onClick = [this] { fetchNames(); };

    view.setViewedComponent (&holder, false);
    view.setScrollBarsShown (true, false);
    for (int i = 0; i < maxRacks; ++i)
        holder.addAndMakeVisible (rows.add (new Row (host, i)));
    setMode (0);
}

void PatchPage::setMode (int m)
{
    mode = m;
    const bool io = m == 2;
    for (auto* c : std::initializer_list<juce::Component*> { &clearAllGroups, &plusBtn, &minusBtn, table.get(), &matrixView })
        c->setVisible (! io);
    for (auto* c : std::initializer_list<juce::Component*> { &profileBox, &autoRouteBtn, &keepPlugins, &fetchBtn, &clearAllBtn, &showUsed, &ipEditor, &view })
        c->setVisible (io);
    resized();
    refresh();
}

PatchPage::~PatchPage() = default;

const ConsoleProfile* PatchPage::currentProfile() const
{
    const int id = profileBox.getSelectedId();
    if (id >= 2) return &host.profiles.getAll()[(size_t) id - 2];
    if (auto* d = host.engine.getDeviceManager().getCurrentAudioDevice())
        return host.profiles.detectForDevice (d->getName());
    return nullptr;
}

void PatchPage::fetchNames()
{
    auto* prof = currentProfile();
    if (prof == nullptr || ! prof->supportsNameFetch())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nomes da mesa",
            "Escolha um perfil de mesa com OSC (Behringer X32, Midas M32 ou X Air) para buscar os nomes pela rede."_t);
        return;
    }
    if (remote.isBusy()) return;

    juce::StringArray addresses;
    for (auto& def : prof->inputs)
        if (def.address.isNotEmpty()) addresses.addIfNotAlreadyThere (def.address);

    const auto ip = ipEditor.getText().trim();
    status = "Consultando a mesa em " + ip + "...";
    repaint();

    remote.fetchChannelInfo (ip, prof->oscPort, addresses,
        [this, prof] (bool ok, const juce::String& message, const ConsoleRemote::InfoMap& info)
        {
            if (ok)
                for (int i = 0; i < maxRacks; ++i)
                {
                    auto& r = host.engine.getRack (i);
                    const auto in = r.getInA();
                    if (! r.used.load() || ! juce::isPositiveAndBelow (in.channel, (int) prof->inputs.size()))
                        continue;
                    auto it = info.find (prof->inputs[(size_t) in.channel].address);
                    if (it == info.end()) continue;
                    if (it->second.name.trim().isNotEmpty()) r.name = it->second.name.trim();
                    if (it->second.colour > 0) r.colour = AutoRouter::colourFromX32 (it->second.colour);
                }
            status = message;
            host.show.touch();
            host.refreshAll();
        });
}

void PatchPage::refresh()
{
    latencyBtn.setOn (mode == 0);
    linkBtn.setOn (mode == 1);
    ioBtn.setOn (mode == 2);
    if (mode == 2)
    {
        for (auto* r : rows) if (r->isVisible()) r->refresh();
        if (showUsed.isOn()) resized();
    }
    else
    {
        table->repaint();
        matrix->repaint();
    }
    repaint();
}

static constexpr int leftW = 150;

void PatchPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    g.setColour (juce::Colour (0xff141415));
    g.fillRect (0, 0, leftW - 4, getHeight());
    g.setColour (juce::Colour (0xff3a3b3e));
    g.drawRect (0, 0, leftW - 4, getHeight(), 1);
    g.drawRect (leftW, 0, getWidth() - leftW, getHeight(), 1);

    if (mode != 2)
    {
        const juce::Colour panel (0xff232324), label (0xffe8e9eb);
        g.setColour (panel);
        g.fillRect (topLeftPanel);
        g.fillRect (racksPanel);
        g.fillRect (161, PG::headerY, PG::tc[5], PG::tableY - PG::headerY - 2);
        g.setColour (label);
        g.setFont (uiFont (22.0f));
        g.drawText ("RACKS", racksPanel, juce::Justification::centred);
        g.setFont (uiFont (16.0f));
        g.drawText (linkMode() ? "LINK GROUPS" : "LATENCY GROUPS", 183, PG::tableY - 34, 220, 26, juce::Justification::centredLeft);
        if (! linkMode())
            g.drawText ("SETTINGS", 161 + PG::tc[2], PG::tableY - 34, PG::tc[5] - PG::tc[2], 26, juce::Justification::centred);
        else
            g.drawText ("LINK", 161 + PG::tc[2], PG::tableY - 34, PG::tc[5] - PG::tc[2], 26, juce::Justification::centred);
        g.setColour (juce::Colour (0xff7d8086));
        g.setFont (uiFont (12.0f));
        g.drawFittedText (linkMode() ? "Clique na grade: põe/tira o rack do grupo. Em LINK, ligue o que os racks do grupo mexem juntos: Gain (ganho e automix), Mute (mute e ON), Plugins (bypass e parâmetros)."_t
                                     : "Clique na grade: põe/tira o rack do grupo. Auto alinha pela maior latência do grupo; arraste o valor para somar atraso."_t,
                          juce::Rectangle<int> (180, 110, 380, 44), juce::Justification::centredLeft, 3);
        return;
    }

    const int ox = leftW + 8;
    g.setColour (Colours::textDim);
    g.setFont (uiFont (12.0f, true));
    g.drawText ("PERFIL DA MESA / INTERFACE", ox, 0, 300, 18, juce::Justification::centredLeft);
    g.drawText ("IP DA MESA", ox + 1022, 0, 200, 18, juce::Justification::centredLeft);
    g.setColour (Colours::text);
    g.setFont (uiFont (13.0f));
    g.drawText (status.isNotEmpty() ? status : host.engine.getDeviceDescription(), ox, 64, 1290, 20, juce::Justification::centredLeft);

    const char* heads[] = { "#", "RACK", "IN A", "IN B", "A/B", "OUT A", "OUT B", "OUT B", "LATENCY GROUP", "LINK GROUP", "INFO" };
    drawHeader (g, { ox, 88, 1300, 26 }, {});
    g.setColour (Colours::textDim);
    g.setFont (uiFont (12.0f, true));
    for (int i = 0; i < 11; ++i)
        g.drawText (heads[i], ox + colX[i] + 4, 88, 150, 26, juce::Justification::centredLeft);
}

void PatchPage::resized()
{
    latencyBtn.setBounds (12, 42, 120, 67);
    linkBtn.setBounds (12, 129, 120, 67);


    // ---- grupos ----
    topLeftPanel = { 161, 33, PG::tc[5], 125 };
    racksPanel = { 577, 33, getWidth() - 577 - 10, 125 };
    clearAllGroups.setBounds (240, 78, 93, 27);
    plusBtn.setBounds (349, 78, 58, 27);
    minusBtn.setBounds (423, 78, 58, 27);
    table->setBounds (161, PG::tableY, PG::tc[5] + 1, getHeight() - PG::tableY - 14);
    matrixView.setBounds (577, PG::headerY, getWidth() - 577 - 10, getHeight() - PG::headerY - 4);
    matrix->setSize (maxRacks * PG::colW + 2, matrixView.getHeight() - matrixView.getScrollBarThickness());

    // ---- I/O ----
    const int ox = leftW + 8;
    profileBox.setBounds (ox, 20, 300, 38);
    autoRouteBtn.setBounds (ox + 308, 16, 250, 44);
    keepPlugins.setBounds (ox + 564, 16, 160, 44);
    clearAllBtn.setBounds (ox + 730, 16, 170, 44);
    ipEditor.setBounds (ox + 1022, 20, 170, 38);
    fetchBtn.setBounds (ox + 1198, 16, 220, 44);
    showUsed.setBounds (ox + 1432, 16, 200, 44);

    view.setBounds (ox, 116, 1300, getHeight() - 120);
    int y = 0;
    for (int i = 0; i < rows.size(); ++i)
    {
        const bool vis = ! showUsed.isOn() || host.engine.getRack (i).used.load();
        rows[i]->setVisible (vis);
        if (vis) { rows[i]->setBounds (0, y, 1300 - 14, 34); y += 34; }
    }
    holder.setSize (1300 - 14, juce::jmax (y, 10));
}

} // namespace mav
