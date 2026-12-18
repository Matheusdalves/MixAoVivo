// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "Panels.h"
#include "RackPage.h"
#include "PluginLook.h"

namespace mav
{

juce::String pageName (Page p)
{
    switch (p)
    {
        case Page::Overview1: return "OVERVIEW 1";
        case Page::Overview2: return "OVERVIEW 2";
        case Page::Rack:      return "RACK";
        case Page::Show:      return "SHOW";
        case Page::Patch:     return "PATCH";
        case Page::Setup:     return "SETUP";
        case Page::NumPages:  break;
    }
    return {};
}

juce::String midiTriggerName (int midi)
{
    if (midi < 0) return "---";
    const int status = midi & 0xff, d1 = (midi >> 8) & 0x7f;
    const int ch = (status & 0x0f) + 1;
    if ((status & 0xf0) == 0x90) return "Note " + juce::MidiMessage::getMidiNoteName (d1, true, true, 4) + " ch" + juce::String (ch);
    if ((status & 0xf0) == 0xb0) return "CC " + juce::String (d1) + " ch" + juce::String (ch);
    if ((status & 0xf0) == 0xc0) return "PC " + juce::String (d1 + 1) + " ch" + juce::String (ch);
    return "MIDI";
}

juce::String userKeyLabel (const Show& show, const UserKey& k)
{
    if (k.label.isNotEmpty()) return k.label;
    switch (k.action)
    {
        case KeyAction::None:            return {};
        case KeyAction::NextSnapshot:    return "NEXT SNAP";
        case KeyAction::PrevSnapshot:    return "PREV SNAP";
        case KeyAction::RecallSnapshot:  return "RECALL " + juce::String (k.param + 1)
                                                + (juce::isPositiveAndBelow (k.param, (int) show.snapshots.size()) ? " " + show.snapshots[(size_t) k.param].name : juce::String());
        case KeyAction::StoreSnapshot:   return "STORE";
        case KeyAction::TapTempo:        return "TAP";
        case KeyAction::NextRack:        return "NEXT RACK";
        case KeyAction::PrevRack:        return "PREV RACK";
        case KeyAction::MuteRack:        return "MUTE " + show.engine.getRack (k.param).name;
        case KeyAction::RackOn:          return "ON " + show.engine.getRack (k.param).name;
        case KeyAction::MuteAll:         return "MUTE ALL";
        case KeyAction::Undo:            return "UNDO";
        case KeyAction::OpenHotPlugin:   return "HOT " + juce::String (k.param + 1);
        case KeyAction::CloseAllWindows: return "CLOSE WIN";
        case KeyAction::GoToPage:        return pageName ((Page) juce::jlimit (0, 5, k.param));
        case KeyAction::NumActions:      break;
    }
    return {};
}

void showUserKeyMenu (UIHost& host, int key, juce::Component* anchor)
{
    auto& k = host.show.userKeys[(size_t) key];
    juce::PopupMenu m, actions;
    m.addSectionHeader ("USER KEY " + juce::String (key + 1));

    for (int a = 0; a < (int) KeyAction::NumActions; ++a)
    {
        const auto act = (KeyAction) a;
        juce::PopupMenu sub;
        auto addParam = [&] (int id, const juce::String& text) { sub.addItem (10000 + a * 1000 + id, text, true, k.action == act && k.param == id); };
        switch (act)
        {
            case KeyAction::RecallSnapshot:
                for (int i = 0; i < juce::jmin (128, (int) host.show.snapshots.size()); ++i)
                    addParam (i, juce::String (i + 1) + "  " + host.show.snapshots[(size_t) i].name);
                if (host.show.snapshots.empty()) sub.addItem (-1, "(nenhum snapshot)", false);
                break;
            case KeyAction::MuteRack:
            case KeyAction::RackOn:
                for (int i = 0; i < maxRacks; ++i)
                    if (host.engine.getRack (i).used.load()) addParam (i, juce::String (i + 1) + "  " + host.engine.getRack (i).name);
                break;
            case KeyAction::OpenHotPlugin:
                for (int i = 0; i < 12; ++i) addParam (i, "Hot Plugin " + juce::String (i + 1));
                break;
            case KeyAction::GoToPage:
                for (int i = 0; i < (int) Page::NumPages; ++i) addParam (i, pageName ((Page) i));
                break;
            default: break;
        }
        if (sub.getNumItems() > 0) actions.addSubMenu (keyActionName (act), sub, true, nullptr, k.action == act);
        else                       actions.addItem (10000 + a * 1000, keyActionName (act), true, k.action == act);
    }
    m.addSubMenu ("Ação"_t, actions);
    m.addItem (1, "Renomear botão..."_t);
    m.addItem (2, "Atalho de teclado: "_t + (k.keyPress.isNotEmpty() ? k.keyPress : juce::String ("---")) + "  (aprender)");
    m.addItem (3, "Limpar atalho de teclado");
    m.addItem (4, "MIDI: " + midiTriggerName (k.midi) + "  (MIDI learn)");
    m.addItem (5, "Limpar MIDI");
    m.addSeparator();
    m.addItem (6, "Limpar user key");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [&host, key] (int r)
    {
        auto& uk = host.show.userKeys[(size_t) key];
        if (r >= 10000)
        {
            uk.action = (KeyAction) ((r - 10000) / 1000);
            uk.param = (r - 10000) % 1000;
            uk.label.clear();
        }
        else if (r == 1)
        {
            askText ("User key", "Texto do botão (vazio = automático):"_t, uk.label, [&host, key] (const juce::String& t)
            {
                host.show.userKeys[(size_t) key].label = t;
                host.show.markDirty();
            });
            return;
        }
        else if (r == 2) { host.learnKey (key); return; }
        else if (r == 3) uk.keyPress.clear();
        else if (r == 4) { host.learnMidi (key); return; }
        else if (r == 5) uk.midi = -1;
        else if (r == 6) uk = UserKey();
        else return;
        host.show.markDirty();
    });
}

void showHotPluginMenu (UIHost& host, int hot, juce::Component* anchor)
{
    juce::PopupMenu m, choose;
    m.addSectionHeader ("HOT PLUGIN " + juce::String (hot + 1));
    if (auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot))
        m.addItem (1, "Usar o plugin selecionado: "_t + host.engine.getRack (host.selectedRack).name + " / " + s->getName());

    for (int r = 0; r < maxRacks; ++r)
    {
        auto& rk = host.engine.getRack (r);
        if (rk.countPlugins() == 0) continue;
        juce::PopupMenu sub;
        for (int s = 0; s < slotsPerRack; ++s)
            if (auto* sl = rk.owned[s].get())
                sub.addItem (1000 + r * slotsPerRack + s, juce::String (s + 1) + "  " + sl->getName());
        choose.addSubMenu (juce::String (r + 1) + "  " + rk.name, sub);
    }
    m.addSubMenu ("Escolher plugin", choose);
    m.addItem (2, "Limpar");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [&host, hot] (int r)
    {
        auto& h = host.show.hotPlugins[(size_t) hot];
        if (r == 1)         { h.rack = host.selectedRack; h.slot = host.selectedSlot; }
        else if (r == 2)    h = {};
        else if (r >= 1000) { h.rack = (r - 1000) / slotsPerRack; h.slot = (r - 1000) % slotsPerRack; }
        else return;
        host.show.markDirty();
    });
}

//==============================================================================
TopBar::TopBar (UIHost& h) : host (h)
{
    for (auto* b : { &prevBtn, &nextBtn, &recallBtn, &storeBtn, &storeNewBtn, &undoBtn, &tapBtn, &lockBtn, &menuBtn })
        addAndMakeVisible (b);
    prevBtn.fontSize = nextBtn.fontSize = 20.0f;
    recallBtn.onColour = Colours::on;
    tapBtn.offColour = Colours::accent;      // TAP em destaque, como na prévia
    tapBtn.textColour = juce::Colours::white;

    prevBtn.onClick = [this]
    {
        if (host.show.snapshots.empty()) return;
        host.selectedSnapshot = juce::jmax (0, (host.selectedSnapshot < 0 ? host.show.current : host.selectedSnapshot) - 1);
        refresh();
    };
    nextBtn.onClick = [this]
    {
        if (host.show.snapshots.empty()) return;
        host.selectedSnapshot = juce::jmin ((int) host.show.snapshots.size() - 1,
                                            (host.selectedSnapshot < 0 ? host.show.current : host.selectedSnapshot) + 1);
        refresh();
    };
    recallBtn.onClick = [this]
    {
        const int s = host.selectedSnapshot >= 0 ? host.selectedSnapshot : host.show.current;
        host.show.recall (s);
        host.selectedSnapshot = host.show.current;
    };
    storeBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        const int s = host.selectedSnapshot >= 0 ? host.selectedSnapshot : host.show.current;
        if (s < 0) { host.show.storeNew ("Snapshot " + juce::String (host.show.snapshots.size() + 1)); host.selectedSnapshot = host.show.current; return; }
        confirm ("STORE", "Gravar o estado atual no snapshot "_t + juce::String (s + 1) + " \"" + host.show.snapshots[(size_t) s].name + "\"?",
                 [this, s] { host.show.store (s); });
    };
    storeNewBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        askText ("STORE NEW", "Nome do novo snapshot:", "Snapshot " + juce::String (host.show.snapshots.size() + 1),
                 [this] (const juce::String& n) { host.show.storeNew (n); host.selectedSnapshot = host.show.current; });
    };
    undoBtn.onClick = [this] { if (! host.isLocked()) host.show.undo(); };

    for (int i = 0; i < (int) Page::NumPages; ++i)
    {
        auto* b = tabs.add (new Btn (pageName ((Page) i)));
        b->fontSize = 14.0f;
        // visual novo: aba escura; a ativa fica destacada com um traço azul embaixo (desenhado em paint)
        b->offColour = juce::Colours::transparentBlack;
        b->textColour = juce::Colour (0xff9a9aa5);
        b->onColour = juce::Colour (0xff1d1d23);
        b->onBorder = juce::Colour (0xff34343c);
        b->onText = juce::Colours::white;
        b->corner = 10.0f;
        b->onClick = [this, i] { host.goToPage ((Page) i); };
        addAndMakeVisible (b);
    }

    addAndMakeVisible (bpm);
    bpm.caption = "BPM";
    bpm.minV = 20.0f; bpm.maxV = 300.0f; bpm.defaultV = 120.0f; bpm.suffix = ""; bpm.showPlus = false;
    bpm.onChange = [this] (float v) { host.engine.setBpm (v); host.show.markDirty(); };
    tapBtn.onClick = [this] { host.show.tapTempo(); refresh(); };
    lockBtn.onClick = [this] { host.setLocked (! host.lockEngaged()); };
    menuBtn.onClick = [this] { host.fileMenu (&menuBtn); };

    // ---- cabeçalho do rack ----
    for (auto* b : { &rackPrev, &rackNext, &rackName, &presetBtn, &linkBtn, &latBtn })
    {
        addChildComponent (b);
        b->offColour = juce::Colour (0xff121216);
        b->border = juce::Colour (0xff26262d);
        b->corner = 9.0f;
    }
    rackPrev.fontSize = rackNext.fontSize = 20.0f;
    rackName.fontSize = 22.0f;
    rackName.chevron = false;
    presetBtn.fontSize = linkBtn.fontSize = latBtn.fontSize = 13.0f;
    presetBtn.chevron = linkBtn.chevron = latBtn.chevron = true;
    rackPrev.onClick = [this] { host.selectRack (host.selectedRack - 1); };
    rackNext.onClick = [this] { host.selectRack (host.selectedRack + 1); };
    rackName.onClick = [this] { host.rackMenu (host.selectedRack, &rackName); };
    presetBtn.onClick = [this] { showRackPresetMenu (host, &presetBtn); };
    linkBtn.onClick = [this] { if (! host.isLocked()) groupMenu (false); };
    latBtn.onClick = [this] { if (! host.isLocked()) groupMenu (true); };
}

void TopBar::groupMenu (bool latency)
{
    const int rack = host.selectedRack;
    auto& R = host.engine.getRack (rack);
    const int cur = latency ? R.latencyGroup : R.linkGroup;
    juce::PopupMenu m;
    m.addItem (1, "Nenhum", true, cur == 0);
    m.addSeparator();
    for (int g = 1; g <= (latency ? numLatencyGroups : numLinkGroups); ++g)
        m.addItem (1 + g, (latency ? "Latency Group " : "Link Group ") + juce::String (g), true, cur == g);
    auto* anchor = latency ? &latBtn : &linkBtn;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, rack, latency] (int r)
    {
        if (r <= 0) return;
        auto& RR = host.engine.getRack (rack);
        if (latency) { RR.latencyGroup = r - 1; host.engine.updateDelays(); }
        else RR.linkGroup = r - 1;
        RR.used = true;
        host.show.markDirty();
        host.refreshAll();
    });
}

void TopBar::refresh()
{
    for (int i = 0; i < tabs.size(); ++i)
        tabs[i]->setOn ((int) host.getPage() == i);
    bpm.setValue ((float) host.engine.getBpm());
    lockBtn.setOn (host.lockEngaged());
    undoBtn.setEnabled (host.show.canUndo());

    const bool rackMode = true; // cabeçalho do rack sempre visível (como no rack performer)
    for (auto* b : { &rackPrev, &rackNext, &rackName, &presetBtn, &linkBtn, &latBtn })
        b->setVisible (rackMode);
    undoBtn.setVisible (! rackMode);
    storeNewBtn.setButtonText (rackMode ? "NEW" : "STORE NEW");
    if (rackMode)
    {
        auto& R = host.engine.getRack (host.selectedRack);
        rackName.setButtonText (juce::String (host.selectedRack + 1) + "  " + (R.name.isNotEmpty() ? R.name : juce::String ("Rack ") + juce::String (host.selectedRack + 1)));
        rackName.stripe = R.colour;
        linkBtn.setButtonText ("Link: " + (R.linkGroup > 0 ? juce::String (R.linkGroup) : juce::String ("-")));
        latBtn.setButtonText ("Latency: " + (R.latencyGroup > 0 ? juce::String (R.latencyGroup) : juce::String ("-")));
        rackPrev.setEnabled (host.selectedRack > 0);
        rackNext.setEnabled (host.selectedRack < host.rackCount() - 1);
    }
    resized();
    repaint();
}

void TopBar::tick()
{
    auto& e = host.engine;
    cpuText = "CPU " + juce::String (juce::roundToInt (e.getCpuUsage() * 100.0)) + "%";
    latText = "LAT " + juce::String (e.getRoundTripLatencyMs(), 1) + " ms";
    srText = e.isDeviceRunning() ? juce::String (e.getSampleRate() / 1000.0, 1) + "k / " + juce::String (e.getBufferSize())
                                   + (e.getXRunCount() > 0 ? "  XR " + juce::String (e.getXRunCount()) : juce::String())
                                 : juce::String ("SEM ÁUDIO"_t);
    if (e.midiActivity.exchange (false)) midiHold = 6;
    midiLed = midiHold > 0;
    if (midiHold > 0) --midiHold;
    repaint (1500, 0, 230, getHeight());
}

void TopBar::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0a0a0c));
    g.setColour (Colours::stripEdge);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    // trilho das abas e traço azul embaixo da aba ativa
    if (! tabs.isEmpty())
    {
        auto rail = tabs.getFirst()->getBounds().getUnion (tabs.getLast()->getBounds()).expanded (5).toFloat();
        g.setColour (juce::Colour (0xff0f0f12));
        g.fillRoundedRectangle (rail, 14.0f);
        g.setColour (Colours::stripEdge);
        g.drawRoundedRectangle (rail.reduced (0.5f), 14.0f, 1.0f);
    }

    // Logo (canto direito, em cima do LOCK/MENU): marca arredondada + MIX AO VIVO
    {
        juce::Rectangle<float> mark (1730.0f, 12.0f, 26.0f, 26.0f);
        g.setColour (Colours::accent);
        g.drawRoundedRectangle (mark.reduced (1.0f), 7.0f, 2.0f);
        g.setColour (juce::Colours::white);
        const float xs[] = { 7.0f, 11.0f, 15.0f, 19.0f }, hs[] = { 6.0f, 12.0f, 4.0f, 8.0f };
        for (int i = 0; i < 4; ++i)
            g.drawLine (mark.getX() + xs[i], mark.getCentreY() - hs[i] * 0.5f, mark.getX() + xs[i], mark.getCentreY() + hs[i] * 0.5f, 2.0f);
    }
    g.setFont (uiFont (18.0f, true));
    g.setColour (Colours::text);
    g.drawText ("MIX", 1764, 6, 46, 38, juce::Justification::centredLeft);
    g.setColour (Colours::textDim);
    g.drawText ("AO VIVO", 1806, 6, 110, 38, juce::Justification::centredLeft);
    if (false)
    {
    g.setColour (Colours::accent);
    g.setFont (uiFont (30.0f, true));
    g.drawText ("MIX", 14, 8, 180, 34, juce::Justification::centredLeft);
    g.setColour (Colours::text);
    g.drawText ("AO VIVO", 14, 40, 180, 34, juce::Justification::centredLeft);
    g.setColour (Colours::textDim);
    g.setFont (uiFont (11.0f));
    g.drawText ("RACK PERFORMER", 16, 72, 180, 16, juce::Justification::centredLeft);
    }

    // Snapshot
    auto sa = snapArea.toFloat();
    g.setColour (juce::Colour (0xff121216));
    g.fillRoundedRectangle (sa, 10.0f);
    g.setColour (juce::Colour (0xff26262d));
    g.drawRoundedRectangle (sa.reduced (0.5f), 10.0f, 1.0f);
    auto& show = host.show;
    const int sel = host.selectedSnapshot >= 0 ? host.selectedSnapshot : show.current;
    const bool pending = sel != show.current && sel >= 0;
    g.setFont (uiFont (30.0f, true));
    g.setColour (pending ? Colours::warn : Colours::accent);
    const int numW = snapArea.getWidth() < 400 ? 66 : 90;
    if (numW < 90) g.setFont (uiFont (24.0f, true));
    g.drawText (sel >= 0 ? juce::String (sel + 1).paddedLeft ('0', 3) : juce::String ("---"), snapArea.withWidth (numW), juce::Justification::centred);
    g.setColour (Colours::text);
    g.setFont (uiFont (numW < 90 ? 19.0f : 24.0f, true));
    const auto name = juce::isPositiveAndBelow (sel, (int) show.snapshots.size()) ? show.snapshots[(size_t) sel].name : juce::String ("(sem snapshots)");
    g.drawText (name, snapArea.withTrimmedLeft (numW + 4).withTrimmedRight (numW < 90 ? 62 : 90), juce::Justification::centredLeft);
    g.setFont (uiFont (12.0f, true));
    if (show.edited && ! pending)
    {
        g.setColour (Colours::warn);
        g.drawText ("EDITED", snapArea.withTrimmedRight (8), juce::Justification::centredRight);
    }
    else if (pending)
    {
        g.setColour (Colours::warn);
        g.drawText ("PREVIEW", snapArea.withTrimmedRight (8), juce::Justification::centredRight);
    }

    // Status
    g.setFont (uiFont (14.0f, true));
    g.setColour (Colours::text);
    g.drawText (cpuText, 1505, 8, 210, 22, juce::Justification::centredLeft);
    g.drawText (latText, 1505, 30, 210, 22, juce::Justification::centredLeft);
    g.setColour (host.engine.isDeviceRunning() ? Colours::textDim : Colours::mute);
    g.drawText (srText, 1505, 52, 210, 22, juce::Justification::centredLeft);
    g.setColour (midiLed ? Colours::on : Colours::control);
    g.fillEllipse (1640.0f, 13.0f, 12.0f, 12.0f);
    g.setColour (Colours::textDim);
    g.setFont (uiFont (12.0f, true));
    g.drawText ("MIDI", 1656, 8, 50, 22, juce::Justification::centredLeft);
    g.drawText (host.show.showName, 1505, 74, 215, 18, juce::Justification::centredLeft);
}

void TopBar::paintOverChildren (juce::Graphics& g)
{
    for (auto* t : tabs)
        if (t->isOn())
        {
            auto r = t->getBounds().toFloat();
            g.setColour (Colours::accent);
            g.fillRoundedRectangle (juce::Rectangle<float> (26.0f, 3.0f).withCentre ({ r.getCentreX(), r.getBottom() - 12.0f }), 1.5f);
        }
}

void TopBar::mouseDown (const juce::MouseEvent& e)
{
    if (snapArea.contains (e.getPosition()))
        host.goToPage (Page::Show);
}

void TopBar::resized()
{
    const bool rackMode = true;
    if (rackMode)
    {
        // < [ 1  Rack 1 ] >
        rackPrev.setBounds (8, 6, 40, 46);
        rackName.setBounds (52, 6, 280, 46);
        rackNext.setBounds (336, 6, 40, 46);
        presetBtn.setBounds (8, 56, 116, 34);
        linkBtn.setBounds (128, 56, 112, 34);
        latBtn.setBounds (244, 56, 132, 34);
    }
    snapArea = rackMode ? juce::Rectangle<int> { 388, 6, 326, 46 } : juce::Rectangle<int> { 210, 6, 504, 46 };
    int x = snapArea.getX();
    auto place = [&] (Btn& b, int w) { b.setBounds (x, 56, w, 34); x += w + 4; };
    if (rackMode) { place (prevBtn, 40); place (nextBtn, 40); place (recallBtn, 86); place (storeBtn, 72); place (storeNewBtn, 72); }
    else { place (prevBtn, 50); place (nextBtn, 50); place (recallBtn, 104); place (storeBtn, 90); place (storeNewBtn, 110); place (undoBtn, 80); }
    for (int i = 0; i < tabs.size(); ++i)
        tabs[i]->setBounds (734 + i * 110, 14, 106, 66);
    bpm.setBounds (1400, 6, 92, 46);
    tapBtn.setBounds (1400, 56, 92, 34);
    lockBtn.setBounds (1728, 46, 90, 44);
    menuBtn.setBounds (1824, 46, 90, 44);
}

//==============================================================================
SidePanel::SidePanel (UIHost& h) : host (h)
{
    for (int i = 0; i < 12; ++i)
    {
        auto* b = hot.add (new Btn());
        b->fontSize = 13.0f;
        b->onClick = [this, i]
        {
            auto& hp = host.show.hotPlugins[(size_t) i];
            if (hp.isSet() && host.engine.getSlot (hp.rack, hp.slot) != nullptr) host.showPlugin (hp.rack, hp.slot);
            else if (! host.isLocked()) showHotPluginMenu (host, i, hot[i]);
        };
        b->onRightClick = [this, i] (const juce::MouseEvent&) { if (! host.isLocked()) showHotPluginMenu (host, i, hot[i]); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < 16; ++i)
    {
        auto* b = keys.add (new Btn());
        b->fontSize = 13.0f;
        b->onClick = [this, i]
        {
            if (host.show.userKeys[(size_t) i].action == KeyAction::None) { if (! host.isLocked()) showUserKeyMenu (host, i, keys[i]); }
            else host.runUserKey (i);
        };
        b->onRightClick = [this, i] (const juce::MouseEvent&) { if (! host.isLocked()) showUserKeyMenu (host, i, keys[i]); };
        addAndMakeVisible (b);
    }
}

void SidePanel::refresh()
{
    for (int i = 0; i < 12; ++i)
    {
        auto& hp = host.show.hotPlugins[(size_t) i];
        auto* b = hot[i];
        auto* s = hp.isSet() ? host.engine.getSlot (hp.rack, hp.slot) : nullptr;
        b->setButtonText ({});
        b->offColour = juce::Colours::transparentBlack;
        b->onColour = Colours::accent.withAlpha (0.22f);
        b->setOn (s != nullptr && host.isPluginOpen (hp.rack, hp.slot));
        b->setTooltip (s != nullptr ? juce::String (hp.rack + 1) + " " + host.engine.getRack (hp.rack).name + " - " + s->getName()
                                    : juce::String ("Hot plugin vazio (clique para escolher)"));
        b->repaint();
    }
    for (int i = 0; i < 16; ++i)
    {
        auto& k = host.show.userKeys[(size_t) i];
        auto* b = keys[i];
        const auto label = userKeyLabel (host.show, k);
        b->setButtonText (label.isNotEmpty() ? label : juce::String ("None"));
        b->textColour = label.isNotEmpty() ? juce::Colours::white : juce::Colour (0xff6f6f7a);
        b->subText = k.keyPress.isNotEmpty() ? k.keyPress.toUpperCase() : juce::String();
        b->offColour = juce::Colour (0xff131317);
        b->border = juce::Colour (0xff26262d);
        b->bold = false;
        b->fontSize = 13.0f;
        b->corner = 7.0f;
        bool on = false;
        if (k.action == KeyAction::MuteRack) on = host.engine.getRack (k.param).mute.load();
        if (k.action == KeyAction::RackOn)   on = host.engine.getRack (k.param).on.load();
        b->onColour = k.action == KeyAction::MuteRack ? Colours::mute : Colours::on;
        b->setOn (on || host.learningKey == i || host.learningMidi == i);
        if (host.learningKey == i || host.learningMidi == i) { b->onColour = Colours::warn; b->subText = "LEARN..."; }
        b->repaint();
    }
    repaint();
}

static constexpr int hotY = 30, hotPitch = 96, keysHeaderY = 606, keysY = 636;
static constexpr float keysPitch = 37.5f;

void SidePanel::paint (juce::Graphics& g)
{
    // visual novo: dois cartões arredondados (HOT PLUGINS e USER KEYS)
    g.fillAll (Colours::background);
    const juce::Colour label (0xff8b8b96);
    {
        auto top = juce::Rectangle<int> (0, 0, getWidth(), keysHeaderY - 4);
        auto bottom = juce::Rectangle<int> (0, keysHeaderY, getWidth(), getHeight() - keysHeaderY);
        for (auto r : { top, bottom })
        {
            g.setColour (Colours::panel);
            fillCard (g, r);
            g.setColour (Colours::stripEdge);
            drawCard (g, r);
        }
    }

    auto header = [&] (int y, const juce::String& text)
    {
        g.setColour (label);
        g.setFont (uiFont (12.0f, true));
        g.drawText (text, 14, y, getWidth() - 28, 24, juce::Justification::centredLeft);
    };
    header (4, "HOT PLUGINS");
    header (keysHeaderY + 4, "USER KEYS");

    // Hot plugins: número + caixinha da cor do plugin + nome / rack
    for (int i = 0; i < 12; ++i)
    {
        auto r = hot[i]->getBounds().toFloat().reduced (2.0f);
        auto& hp = host.show.hotPlugins[(size_t) i];
        auto* s = hp.isSet() ? host.engine.getSlot (hp.rack, hp.slot) : nullptr;
        g.setColour (juce::Colour (0xff131317));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (juce::Colour (0xff24242b));
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
        g.setColour (juce::Colour (0xff6f6f7a));
        g.setFont (uiFont (11.0f, true));
        g.drawText (juce::String (i + 1), r.withWidth (20.0f).withHeight (24.0f).translated (4.0f, 4.0f), juce::Justification::centredLeft);
        auto box = juce::Rectangle<float> (r.getX() + 24.0f, r.getY() + 8.0f, 16.0f, 16.0f);
        if (s == nullptr)
        {
            g.setColour (juce::Colour (0xff2c2c34));
            g.drawRoundedRectangle (box, 5.0f, 1.5f);
            g.setColour (juce::Colour (0xff5d5d68));
            g.setFont (uiFont (11.0f));
            g.drawText ("vazio", r.withTrimmedLeft (46.0f).withHeight (32.0f), juce::Justification::centredLeft);
            continue;
        }
        auto& rk = host.engine.getRack (hp.rack);
        g.setColour (! s->bypassed.load() && rk.on.load() ? Colours::on : juce::Colour (0xff3a3a42));
        g.drawRoundedRectangle (box, 5.0f, 2.0f);
        g.setColour (juce::Colours::white);
        g.setFont (uiFont (12.0f, true));
        g.drawFittedText (s->getName(), juce::Rectangle<float> (r.getX() + 46.0f, r.getY() + 4.0f, r.getWidth() - 50.0f, 24.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.7f);
        if (! rk.colour.isTransparent()) { g.setColour (rk.colour); g.fillRoundedRectangle (r.getX() + 8.0f, r.getBottom() - 9.0f, 26.0f, 3.0f, 1.5f); }
        g.setColour (Colours::textDim);
        g.setFont (uiFont (11.0f));
        g.drawFittedText (juce::String (hp.rack + 1) + "  " + (rk.name.isNotEmpty() ? rk.name : "Rack " + juce::String (hp.rack + 1)),
                          juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 32.0f, r.getWidth() - 14.0f, r.getHeight() - 44.0f).toNearestInt(),
                          juce::Justification::centredLeft, 2, 0.8f);
    }

    // User keys: número + botão
    g.setFont (uiFont (15.0f));
    g.setColour (label);
    for (int i = 0; i < 16; ++i)
    {
        auto r = keys[i]->getBounds();
        g.drawText (juce::String (i + 1), r.getX() - 22, r.getY(), 20, r.getHeight(), juce::Justification::centredRight);
    }
}

void SidePanel::resized()
{
    const int w = (getWidth() - 12) / 2;
    for (int i = 0; i < 12; ++i)
        hot[i]->setBounds (4 + (i % 2) * (w + 4), hotY + (i / 2) * hotPitch, w, hotPitch - 4);
    for (int i = 0; i < 16; ++i)
    {
        const int col = i % 2;
        const int x = col == 0 ? 26 : 26 + 104;
        keys[i]->setBounds (x, keysY + juce::roundToInt ((i / 2) * keysPitch), 80, 33);
    }
}

} // namespace mav
