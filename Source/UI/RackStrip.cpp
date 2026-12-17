// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "RackStrip.h"
#include "PluginLook.h"

namespace mav
{

namespace OV
{
    const juce::Colour stripBg  { 0xff0f0f12 };
    const juce::Colour stripEdge{ 0xff1e1e24 };
    const juce::Colour headerBg { 0xff0f0f12 };
    const juce::Colour boxBg    { 0xff08080a };
    const juce::Colour boxEdge  { 0xff39393e };
    const juce::Colour frame    { 0xff0f0f12 };
    const juce::Colour slotBg   { 0xff0c0c0e };
    const juce::Colour label    { 0xffb7b7bb };
    const juce::Colour plugin   { 0xff4f7dff };
    const juce::Colour blueBg   { 0xff1a2350 };
    const juce::Colour green    { 0xff3ddc84 };

    // posições da faixa vertical (y), iguais ao rack performer
    constexpr int headerH = 34;
    constexpr int inLabelY = 36, inSelY = 47, inNameY = 72, amBoxY = 92;
    constexpr int inABY = 134, inMeterY = 158, meterH = 112, gainY = 276, onY = 324;
    constexpr int frameY = 352, slotY = 362, slotPitch = 31, slotH = 27;
    constexpr int scRowY = 618, ltncY = 640, frameBottom = 664;
    constexpr int outLabelY = 668, outSelY = 680, outABY = 724, outMeterY = 746, outGainY = 864, muteY = 912;
}

int RackStrip::Y (int y) const
{
    using namespace OV;
    const int dy = extraH();
    if (dy == 0) return y;
    // a altura extra vai 30% para cada medidor e 40% para os slots
    const int a = juce::roundToInt (dy * 0.3f), c = a, b = dy - a - c;
    auto stretch = [] (int v, int from, int len, int add) { return from + juce::roundToInt ((float) (v - from) * (float) (len + add) / (float) len); };
    const int slotEnd = slotY + slotsPerRack * slotPitch;
    if (y <= inMeterY) return y;
    if (y <= inMeterY + meterH) return stretch (y, inMeterY, meterH, a);
    if (y <= slotY) return y + a;
    if (y <= slotEnd) return a + stretch (y, slotY, slotEnd - slotY, b);
    if (y <= outMeterY) return y + a + b;
    if (y <= outMeterY + meterH) return a + b + stretch (y, outMeterY, meterH, c);
    return y + dy;
}

static void styleSel (Btn& b)
{
    b.offColour = OV::boxBg;
    b.border = OV::boxEdge;
    b.chevron = true;
    b.bold = false;
    b.fontSize = 12.0f;
    b.corner = 6.0f;
    b.just = juce::Justification::centredLeft;
}

static void styleAB (Btn& b)
{
    b.offColour = juce::Colour (0xff050507);
    b.onColour = OV::blueBg;
    b.border = juce::Colour (0xff5a5a5f);
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.bold = false;
    b.fontSize = 11.0f;
    b.corner = 3.0f;
}

RackStrip::RackStrip (UIHost& h, Style s) : host (h), style (s), bandView (h.engine)
{
    addAndMakeVisible (nameBtn);
    nameBtn.offColour = juce::Colours::transparentBlack;
    nameBtn.onColour = juce::Colours::transparentBlack;
    nameBtn.bold = false;
    nameBtn.fontSize = style == Style::Compact ? 12.0f : 16.0f;
    nameBtn.onClick = [this]
    {
        if (renaming) return;   // soltou o botão depois de segurar: já está nomeando
        if (host.selectedRack == rack && style != Style::Compact) host.goToPage (Page::Rack);
        else host.selectRack (rack);
    };
    nameBtn.onRightClick = [this] (const juce::MouseEvent&) { if (! host.isLocked()) host.rackMenu (rack, &nameBtn); };
    nameBtn.onLongPress = [this] { if (! host.isLocked()) startRename(); };
    nameBtn.onDoubleClick = [this] { if (renaming) return; host.selectRack (rack); host.goToPage (Page::Rack); };
    nameBtn.setTooltip ("Clique: seleciona o rack. Duplo clique: abre a página RACK. Clicar e segurar: muda o nome (TAB vai para o próximo). Clique direito: menu do rack."_t);

    addChildComponent (nameEdit);
    nameEdit.setJustification (juce::Justification::centred);
    nameEdit.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff060608));
    nameEdit.setColour (juce::TextEditor::textColourId, juce::Colours::white);
    nameEdit.setColour (juce::TextEditor::outlineColourId, Colours::accent);
    nameEdit.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
    nameEdit.setColour (juce::TextEditor::highlightColourId, Colours::accent);
    nameEdit.setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
    nameEdit.setSelectAllWhenFocused (true);
    nameEdit.onReturnKey = [this] { finishRename (true); };
    nameEdit.onEscapeKey = [this] { finishRename (false); };
    nameEdit.onFocusLost = [this] { finishRename (true); };
    nameEdit.onTab = [this] (int dir)
    {
        finishRename (true);
        // próxima faixa visível da mesma tela (as faixas são irmãs, na ordem em que aparecem)
        if (auto* parent = getParentComponent())
        {
            juce::Array<RackStrip*> shown;
            for (auto* c : parent->getChildren())
                if (auto* st = dynamic_cast<RackStrip*> (c); st != nullptr && st->isVisible() && st->style == style)
                    shown.add (st);
            const int i = shown.indexOf (this) + dir;
            if (juce::isPositiveAndBelow (i, shown.size()))
                shown[i]->startRename();
        }
    };

    addAndMakeVisible (onBtn);
    addAndMakeVisible (muteBtn);
    onBtn.offColour = juce::Colour (0xff0e0e11);
    onBtn.onColour = juce::Colour (0xff0c2016);
    onBtn.border = juce::Colour (0xff26262d);
    onBtn.onBorder = OV::green;
    onBtn.textColour = juce::Colour (0xff626267);
    onBtn.onText = OV::green;
    onBtn.bold = false;
    onBtn.corner = 7.0f;
    muteBtn.offColour = juce::Colour (0xff140c0e);
    muteBtn.border = juce::Colour (0xff4a2028);
    muteBtn.textColour = juce::Colour (0xffff6b7a);
    muteBtn.onBorder = Colours::mute;
    muteBtn.bold = false;
    muteBtn.corner = 7.0f;
    onBtn.fontSize = muteBtn.fontSize = style == Style::Compact ? 11.0f : 14.0f;
    onBtn.onClick = [this] { if (! host.isLocked()) host.show.setOn (rack, ! host.engine.getRack (rack).on.load()); };
    muteBtn.onClick = [this] { if (! host.isLocked()) host.show.setMute (rack, ! host.engine.getRack (rack).mute.load()); };

    for (int i = 0; i < slotsPerRack; ++i)
    {
        auto& b = slots[i];
        addAndMakeVisible (b);
        b.fontSize = style == Style::Compact ? 10.0f : 12.0f;
        b.bold = style != Style::Compact;
        b.corner = 6.0f;
        b.onClick = [this, i] { slotClicked (i); };
        b.onRightClick = [this, i] (const juce::MouseEvent&) { if (! host.isLocked()) host.pluginMenu (rack, i, &slots[i]); };
    }

    if (style == Style::Compact)
    {
        addAndMakeVisible (miniMeter);
        // visual novo: knob de entrada e de saída também em cada rack da OVERVIEW 2
        addAndMakeVisible (inKnob);
        addAndMakeVisible (outKnob);
        for (auto* k : { &inKnob, &outKnob }) { k->minV = -24.0f; k->maxV = 24.0f; }
        inKnob.onChange = [this] (float v) { if (! host.isLocked()) host.show.setInGain (rack, v); };
        outKnob.onChange = [this] (float v) { if (! host.isLocked()) host.show.setOutGain (rack, v); };
    }
    else
    {
        for (auto* c : std::initializer_list<juce::Component*> { &inSel, &amBox, &inA, &inB, &inMeter, &inValue, &inKnob,
                                                                  &outSel, &outA, &outB, &outMeter, &outValue, &outKnob })
            addAndMakeVisible (c);
        styleSel (inSel); styleSel (outSel);
        styleAB (inA); styleAB (inB); styleAB (outA); styleAB (outB);

        inSel.onClick = [this] { if (! host.isLocked()) host.ioMenu (rack, true, host.engine.getRack (rack).useInB.load(), &inSel); };
        auto setInB = [this] (bool b)
        {
            auto& r = host.engine.getRack (rack);
            if (host.isLocked() || r.useInB.load() == b) return;
            const int before = r.numChannels();
            r.useInB = b;
            if (r.numChannels() != before) host.engine.refreshRackChannels (rack);
            host.show.markDirty();
        };
        inA.onClick = [setInB] { setInB (false); };
        inB.onClick = [setInB] { setInB (true); };
        inA.setTooltip ("Usar a entrada A"); inB.setTooltip ("Usar a entrada B");

        amBox.offColour = OV::boxBg;
        amBox.onColour = juce::Colour (0xff221c40);
        amBox.border = juce::Colour (0xff1c1c1e);
        amBox.onBorder = Colours::automix;
        amBox.textColour = juce::Colour (0xff2c2c2e);
        amBox.onText = juce::Colour (0xffd8c4f2);
        amBox.bold = false;
        amBox.fontSize = 10.0f;
        amBox.corner = 7.0f;
        amBox.setButtonText ("AUTOMIX");
        amBox.setTooltip ("Liga/desliga o automix deste rack (clique direito: modo e peso)");
        amBox.onClick = [this]
        {
            if (host.isLocked()) return;
            auto& r = host.engine.getRack (rack);
            host.show.setAutomix (rack, ! r.automixOn.load(), r.automixMode.load(), r.automixWeightDb.load());
        };
        amBox.onRightClick = [this] (const juce::MouseEvent&)
        {
            if (host.isLocked()) return;
            auto& r = host.engine.getRack (rack);
            juce::PopupMenu m;
            m.addItem (1, "Automix ligado", true, r.automixOn.load());
            m.addSeparator();
            m.addItem (10, "AUTO", true, r.automixMode.load() == 0);
            m.addItem (11, "MANUAL", true, r.automixMode.load() == 1);
            m.addItem (12, "MUTE", true, r.automixMode.load() == 2);
            m.addSeparator();
            for (int w = -12; w <= 12; w += 3)
                m.addItem (100 + w, "Peso " + juce::String (w > 0 ? "+" : "") + juce::String (w) + " dB", true, std::abs (r.automixWeightDb.load() - (float) w) < 0.01f);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&amBox), [this] (int res)
            {
                auto& rr = host.engine.getRack (rack);
                bool on = rr.automixOn.load(); int mode = rr.automixMode.load(); float w = rr.automixWeightDb.load();
                if (res == 1) on = ! on;
                else if (res >= 10 && res <= 12) { mode = res - 10; on = true; }
                else if (res >= 88 && res <= 112) w = (float) (res - 100);
                else return;
                host.show.setAutomix (rack, on, mode, w);
            });
        };

        for (auto* m : { &inMeter, &outMeter }) { m->labelW = 24.0f; m->fontSize = 8.5f; m->barW = 3.0f; }

        for (auto* v : { &inValue, &outValue })
        {
            v->pill = true;
            v->minV = -24.0f; v->maxV = 24.0f;
        }
        for (auto* k : { &inKnob, &outKnob }) { k->minV = -24.0f; k->maxV = 24.0f; }
        auto setIn = [this] (float v) { if (! host.isLocked()) host.show.setInGain (rack, v); };
        inValue.onChange = setIn;
        inKnob.onChange = setIn;

        outSel.onClick = [this] { if (! host.isLocked()) host.ioMenu (rack, false, editingOutB, &outSel); };
        outA.onClick = [this] { editingOutB = false; refresh(); };
        outB.onClick = [this] { editingOutB = true; refresh(); };
        outB.onRightClick = [this] (const juce::MouseEvent&)
        {
            if (host.isLocked()) return;
            auto& r = host.engine.getRack (rack);
            r.outBOn = ! r.outBOn.load();
            host.show.markDirty();
            refresh();
        };
        outA.setTooltip ("Editar a saída A"_t);
        outB.setTooltip ("Clique: editar a saída B.  Clique direito: liga/desliga a saída B."_t);
        auto setOut = [this] (float v) { if (! host.isLocked()) host.show.setOutGain (rack, v); };
        outValue.onChange = setOut;
        outKnob.onChange = setOut;
    }

    // Automix (modo AUTOMIX da Overview)
    for (auto* c : std::initializer_list<juce::Component*> { &amOn, &amAuto, &amMan, &amMute, &amWeight, &amMeter })
        addChildComponent (c);
    amWeight.caption = "WEIGHT";
    amWeight.minV = -15.0f; amWeight.maxV = 15.0f;
    auto setAm = [this] (int mode) { auto& r = host.engine.getRack (rack); host.show.setAutomix (rack, r.automixOn.load(), mode, r.automixWeightDb.load()); };
    amOn.onClick   = [this] { if (host.isLocked()) return; auto& r = host.engine.getRack (rack); host.show.setAutomix (rack, ! r.automixOn.load(), r.automixMode.load(), r.automixWeightDb.load()); };
    amAuto.onClick = [this, setAm] { if (! host.isLocked()) setAm (0); };
    amMan.onClick  = [this, setAm] { if (! host.isLocked()) setAm (1); };
    amMute.onClick = [this, setAm] { if (! host.isLocked()) setAm (2); };
    amWeight.onChange = [this] (float v) { if (host.isLocked()) return; auto& r = host.engine.getRack (rack); host.show.setAutomix (rack, r.automixOn.load(), r.automixMode.load(), v); };

    // DUCKER
    for (auto* c : std::initializer_list<juce::Component*> { &dkVoice, &dkDuck, &dkMeter, &soloBtn, &afbOff, &afbLive, &afbFixed, &afbClear })
        addChildComponent (c);
    dkMeter.colour = Colours::ducker;
    auto setRole = [this] (int role)
    {
        if (host.isLocked()) return;
        auto& r = host.engine.getRack (rack);
        r.duckRole = r.duckRole.load() == role ? 0 : role;
        host.show.markDirty();
        host.refreshAll();
    };
    dkVoice.onClick = [setRole] { setRole (1); };
    dkDuck.onClick = [setRole] { setRole (2); };
    dkVoice.setTooltip ("VOZ: quando este rack tem sinal, os racks ABAIXA baixam");
    dkDuck.setTooltip ("ABAIXA: este rack baixa quando algum rack VOZ fala");

    // SOLO
    soloBtn.fontSize = 18.0f;
    soloBtn.onClick = [this]
    {
        auto& r = host.engine.getRack (rack);
        const bool on = ! r.solo.load();
        if (! juce::ModifierKeys::currentModifiers.isCtrlDown()) host.engine.clearSolo();   // Ctrl+clique: soma vários
        r.solo = on;
        host.refreshAll();
    };
    soloBtn.setTooltip ("Ouvir este rack na saída de SOLO (fone). Ctrl+clique: soma vários racks"_t);

    // ANTI-MIC
    auto setAfb = [this] (int m)
    {
        if (host.isLocked()) return;
        host.engine.getRack (rack).afbMode = m;
        host.show.markDirty();
        host.refreshAll();
    };
    afbOff.onClick = [setAfb] { setAfb (0); };
    afbLive.onClick = [setAfb] { setAfb (1); };
    afbFixed.onClick = [setAfb] { setAfb (2); };
    afbLive.setTooltip ("LIVE: detecta microfonia e corta sozinho");
    afbFixed.setTooltip ("FIXO: mantém os cortes já feitos, sem procurar novos"_t);
    afbOff.setTooltip ("OFF: sem cortes (os cortes ficam guardados)");
    afbClear.onClick = [this]
    {
        if (host.isLocked()) return;
        host.engine.clearNotches (rack);
        host.show.markDirty();
        host.refreshAll();
    };
    afbClear.setTooltip ("Apagar os cortes deste rack");
    for (int k = 0; k < 8; ++k)
    {
        auto& b = notchBtns[k];
        b.offColour = juce::Colour (0xff0c0c0e);
        b.border = juce::Colour (0xff2b2b2d);
        b.bold = false;
        b.fontSize = 11.0f;
        b.corner = 6.0f;
        b.onClick = [this, k]
        {
            if (host.isLocked()) return;
            auto& r = host.engine.getRack (rack);
            if (r.notchFreq[k].load() <= 0.0f) return;
            juce::PopupMenu m;
            m.addSectionHeader (juce::String (r.notchFreq[k].load(), 0) + " Hz");
            for (int d : { -3, -6, -9, -12, -18, -24 })
                m.addItem (100 - d, juce::String (d) + " dB", true, std::abs (r.notchGainDb[k].load() - (float) d) < 0.5f);
            m.addSeparator();
            m.addItem (1, "Remover este corte");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&notchBtns[k]), [this, k] (int res)
            {
                auto& rr = host.engine.getRack (rack);
                if (res == 1) { rr.notchGainDb[k] = 0.0f; rr.notchFreq[k] = 0.0f; }
                else if (res > 100) rr.notchGainDb[k] = (float) (100 - res);
                else return;
                host.show.markDirty();
                host.refreshAll();
            });
        };
        addChildComponent (b);
    }

    // BANDA AUTO
    addChildComponent (bandLockBtn);
    addChildComponent (bandView);
    bandLockBtn.fontSize = 13.0f;
    bandLockBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        auto& r = host.engine.getRack (rack);
        r.bandLock = ! r.bandLock.load();
        host.show.markDirty();
        refresh();
    };
    bandLockBtn.setTooltip ("TRAVAR: o BANDA AUTO não mexe neste rack (bumbo, solo de propósito...)"_t);

    setRack (0);
}

void RackStrip::setRack (int index)
{
    if (index != rack) editingOutB = false;
    rack = juce::jlimit (0, maxRacks - 1, index);
    auto& r = host.engine.getRack (rack);
    inMeter.sources[0] = &r.inPeak[0];   inMeter.sources[1] = &r.inPeak[1];   inMeter.clip = &r.clipIn;
    outMeter.sources[0] = &r.outPeak[0]; outMeter.sources[1] = &r.outPeak[1]; outMeter.clip = &r.clipOut;
    miniMeter.source = &r.outPeak[0];
    miniMeter.clip = &r.clipOut;
    amMeter.source = &r.automixGain;
    dkMeter.source = &host.engine.duckGain;
    bandView.rack = rack;
    notchCache.clear();
    refresh();
}

void RackStrip::setView (int v)
{
    if (view == v || style == Style::Compact) return;
    view = v;
    resized();
    refresh();
}

void RackStrip::updateNotches()
{
    auto& r = host.engine.getRack (rack);
    juce::String key;
    for (int k = 0; k < 8; ++k) key << r.notchFreq[k].load() << ":" << r.notchGainDb[k].load() << ";";
    key << r.afbMode.load();
    if (key == notchCache) return;
    notchCache = key;
    const bool active = r.afbMode.load() != 0;
    for (int k = 0; k < 8; ++k)
    {
        auto& b = notchBtns[k];
        const float f = r.notchFreq[k].load(), g = r.notchGainDb[k].load();
        if (f > 0.0f && g < -0.1f)
        {
            const auto ft = f >= 1000.0f ? juce::String (f / 1000.0f, f >= 10000.0f ? 1 : 2) + "k" : juce::String (juce::roundToInt (f));
            b.setButtonText (ft + "  " + juce::String (juce::roundToInt (g)));
            b.textColour = active ? Colours::antimic.brighter (0.3f) : OV::label.withAlpha (0.5f);
        }
        else
        {
            b.setButtonText ("-");
            b.textColour = OV::label.withAlpha (0.3f);
        }
        b.repaint();
    }
}

void RackStrip::slotClicked (int i)
{
    const auto mods = juce::ModifierKeys::currentModifiers;
    auto* slot = host.engine.getSlot (rack, i);
    host.selectedSlot = i;
    if (slot != nullptr)
    {
        if (mods.isAltDown() || mods.isShiftDown())
        {
            if (! host.isLocked()) host.show.setBypass (rack, i, ! slot->bypassed.load());
        }
        else
            host.showPlugin (rack, i);
    }
    else if (! host.isLocked())
        host.pluginMenu (rack, i, &slots[i]);
}

void RackStrip::refresh()
{
    auto& r = host.engine.getRack (rack);
    const bool used = r.used.load();
    const auto name = r.name.isNotEmpty() ? r.name : "Rack " + juce::String (rack + 1);

    if (style == Style::Compact)
    {
        nameBtn.setButtonText (juce::String (rack + 1) + "  " + (used ? r.name : juce::String()));
        nameBtn.just = juce::Justification::centredLeft;
        nameBtn.stripe = used ? r.colour : juce::Colours::transparentBlack;
    }
    else
    {
        nameBtn.setButtonText (name);
        nameBtn.setTooltip (juce::String (rack + 1) + ": " + name);
    }
    nameBtn.textColour = juce::Colours::white;

    onBtn.setOn (r.on.load());
    muteBtn.setOn (r.mute.load());

    for (int i = 0; i < slotsPerRack; ++i)
    {
        auto& bt = slots[i];
        if (auto* s = r.owned[i].get())
        {
            const bool byp = s->bypassed.load() || ! r.on.load();
            const bool open = host.isPluginOpen (rack, i);
            bt.setButtonText (s->getName());
            bt.just = juce::Justification::centredLeft;
            // visual novo: caixinha escura com contorno e faixa na cor do tipo de plugin (EQ, dinâmica, reverb...)
            const auto kc = PluginLook::colourOf (s->description);
            bt.offColour = juce::Colour (0xff121215);
            bt.textColour = byp ? juce::Colour (0xff6f6f7a) : juce::Colours::white;
            bt.border = open ? juce::Colours::white : (byp ? kc.withMultipliedSaturation (0.2f).withMultipliedAlpha (0.5f) : kc);
            bt.stripe = style == Style::Compact ? juce::Colours::transparentBlack : (byp ? kc.withMultipliedAlpha (0.3f) : kc);
            bt.corner = 7.0f;
            bt.setTooltip (s->getName() + (byp ? " (bypass)" : "") + "  |  clique: abre na página RACK, Alt+clique: bypass, clique direito: menu"_t);
        }
        else
        {
            bt.setButtonText (style == Style::Compact ? juce::String() : juce::String ("+"));
            bt.just = juce::Justification::centred;
            bt.offColour = style == Style::Compact ? Colours::pluginSlot : OV::slotBg;
            bt.textColour = juce::Colour (0xff49494e);
            bt.border = juce::Colour (0xff1f1f25);
            bt.stripe = juce::Colours::transparentBlack;
            bt.setTooltip ("Adicionar plugin");
        }
        bt.setOn (false);
        bt.repaint();
    }

    if (style == Style::Compact)
    {
        inKnob.setValue (r.inGainDb.load());
        outKnob.setValue (r.outGainDb.load());
    }

    if (style == Style::Vertical)
    {
        const auto inNames = host.engine.getInputNames();
        const bool b = r.useInB.load();
        const auto in = b ? r.getInB() : r.getInA();
        inSel.setButtonText (in.isValid() ? "In " + in.toString() : juce::String());
        inName = in.isValid() ? inNames[in.channel] + (in.stereo ? " / " + inNames[in.channel + 1] : juce::String()) : juce::String();
        inSel.setTooltip (inName);
        inA.setOn (! b); inB.setOn (b);
        inValue.setValue (r.inGainDb.load());
        inKnob.setValue (r.inGainDb.load());

        const auto out = editingOutB ? r.getOutB() : r.getOutA();
        outSel.setButtonText (out.isValid() ? "Out " + out.toString() : juce::String());
        const auto outNames = host.engine.getOutputNames();
        outSel.setTooltip (out.isValid() ? outNames[out.channel] : juce::String());
        outA.setOn (! editingOutB);
        outB.setOn (editingOutB);
        outB.setButtonText (r.outBOn.load() && r.getOutB().isValid() ? juce::String::fromUTF8 ("B \xe2\x80\xa2") : juce::String ("B"));
        outValue.setValue (r.outGainDb.load());
        outKnob.setValue (r.outGainDb.load());

        amBox.setOn (r.automixOn.load());
        const int mode = r.automixMode.load();
        amBox.setButtonText (r.automixOn.load() ? juce::String ("AUTOMIX ") + (mode == 0 ? "AUTO" : mode == 1 ? "MAN" : "MUTE") : juce::String ("AUTOMIX"));

        const int lat = host.engine.getRackLatency (rack) + r.delaySamples.load();
        const double sr = juce::jmax (1.0, host.engine.getSampleRate());
        latencyText = lat > 0 ? juce::String (lat * 1000.0 / sr, 1) + "ms" : juce::String ("N/A");
    }

    amOn.setOn (r.automixOn.load());
    const int mode = r.automixMode.load();
    amAuto.setOn (mode == 0); amMan.setOn (mode == 1); amMute.setOn (mode == 2);
    amWeight.setValue (r.automixWeightDb.load());

    dkVoice.setOn (r.duckRole.load() == 1);
    dkDuck.setOn (r.duckRole.load() == 2);
    dkMeter.setVisible (view == 2 && r.duckRole.load() == 2);
    soloBtn.setOn (r.solo.load());
    afbOff.setOn (r.afbMode.load() == 0);
    afbLive.setOn (r.afbMode.load() == 1);
    afbFixed.setOn (r.afbMode.load() == 2);
    if (view == 4) updateNotches();
    bandLockBtn.setOn (r.bandLock.load());

    setAlpha (used || style == Style::Vertical ? 1.0f : 0.55f);
    repaint();
}

void RackStrip::tick()
{
    if (inMeter.isVisible())  inMeter.tick();
    if (outMeter.isVisible()) outMeter.tick();
    if (miniMeter.isVisible()) miniMeter.tick();
    if (amMeter.isVisible()) amMeter.tick();
    if (dkMeter.isVisible()) dkMeter.tick();
    if (view == 4) updateNotches();
    if (bandView.isVisible()) bandView.tick();
}

void RackStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const bool sel = host.selectedRack == rack;

    if (style == Style::Compact)
    {
        g.setColour (sel ? Colours::panelLight.brighter (0.04f) : Colours::strip);
        g.fillRoundedRectangle (b, 9.0f);
        g.setColour (sel ? juce::Colour (0xff6a6a78) : Colours::stripEdge);
        g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, sel ? 2.0f : 1.0f);
        return;
    }

    const int w = getWidth();
    g.setColour (OV::stripBg);
    g.fillRoundedRectangle (b, 10.0f);

    auto& r = host.engine.getRack (rack);
    if (r.used.load() && ! r.colour.isTransparent())
    {
        // faixa da cor do rack no topo do cartão
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip;
        clip.addRoundedRectangle (b, 10.0f);
        g.reduceClipRegion (clip);
        g.setColour (r.colour);
        g.fillRect (0, 0, w, 4);
    }

    if (view == 0)
    {
        g.setColour (OV::label);
        g.setFont (uiFont (9.0f));
        g.drawText ("INPUT", 0, OV::inLabelY, w, 11, juce::Justification::centred);
        g.drawText ("OUTPUT", 0, Y (OV::outLabelY), w, 11, juce::Justification::centred);

        // nome do canal de entrada
        juce::Rectangle<int> nameBox (4, OV::inNameY, w - 8, 16);
        g.setColour (OV::boxBg);
        g.fillRect (nameBox);
        g.setColour (OV::label);
        g.setFont (uiFont (10.0f));
        g.drawFittedText (inName, nameBox.reduced (3, 0), juce::Justification::centredLeft, 1, 0.8f);

        // moldura dos plugins
        g.setColour (OV::frame);
        g.fillRect (0, Y (OV::frameY), w, Y (OV::frameBottom) - Y (OV::frameY));
        g.setColour (juce::Colour (0xff0c0c0e));
        g.fillRect (5, Y (OV::slotY) - 5, w - 10, Y (OV::slotY + slotsPerRack * OV::slotPitch) - Y (OV::slotY) + 4);

        // linha extra e LTNC
        g.setColour (juce::Colour (0xff0f0f11));
        g.fillRect (5, Y (OV::scRowY), w - 10, 18);
        g.fillRect (5, Y (OV::ltncY), w - 10, 18);
        g.setFont (uiFont (10.0f));
        g.setColour (OV::label.withAlpha (0.7f));
        g.drawText ("LTNC", 9, Y (OV::ltncY), 40, 18, juce::Justification::centredLeft);
        g.drawText (latencyText, w / 2 - 4, Y (OV::ltncY), w / 2 - 4, 18, juce::Justification::centredLeft);
    }

    g.setColour (sel ? juce::Colour (0xff6a6a78) : OV::stripEdge);
    g.drawRoundedRectangle (b.reduced (sel ? 1.0f : 0.5f), 10.0f, sel ? 2.0f : 1.0f);
}

void RackStrip::startRename()
{
    if (renaming) return;
    host.selectRack (rack);
    renaming = true;
    auto& r = host.engine.getRack (rack);
    nameEdit.setFont (uiFont (style == Style::Compact ? 13.0f : 16.0f, true));
    nameEdit.setIndents (4, juce::jmax (0, (nameBtn.getHeight() - 20) / 2));
    nameEdit.setBounds (nameBtn.getBounds());
    nameEdit.setText (r.used.load() || r.name.isNotEmpty() ? r.name : juce::String(), false);
    nameEdit.setVisible (true);
    nameEdit.toFront (false);
    nameEdit.grabKeyboardFocus();
    nameEdit.selectAll();
}

void RackStrip::finishRename (bool save)
{
    if (! renaming) return;
    renaming = false;   // antes de esconder: esconder tira o foco e chamaria de novo
    const auto text = nameEdit.getText().trim();
    nameEdit.setVisible (false);
    if (save && text.isNotEmpty() && text != host.engine.getRack (rack).name)
        host.show.setRackName (rack, text);
    refresh();
}

void RackStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && ! host.isLocked()) host.rackMenu (rack, this);
    else host.selectRack (rack);
}

void RackStrip::resized()
{
    if (style == Style::Compact) layoutCompact();
    else layoutVertical();
}

void RackStrip::layoutVertical()
{
    using namespace OV;
    const int w = getWidth();
    nameBtn.setBounds (2, 1, w - 4, headerH - 2);

    const std::initializer_list<juce::Component*> normal { &inSel, &amBox, &inA, &inB, &inValue, &inKnob, &onBtn,
                                                            &outSel, &outA, &outB, &outMeter, &outValue, &outKnob };
    const std::initializer_list<juce::Component*> amList { &amOn, &amAuto, &amMan, &amMute, &amWeight, &amMeter };
    const std::initializer_list<juce::Component*> dkList { &dkVoice, &dkDuck };
    const std::initializer_list<juce::Component*> afbList { &afbOff, &afbLive, &afbFixed, &afbClear };
    for (auto* c : normal) c->setVisible (view == 0);
    for (auto& sl : slots) sl.setVisible (view == 0);
    for (auto* c : amList) c->setVisible (view == 1);
    for (auto* c : dkList) c->setVisible (view == 2);
    soloBtn.setVisible (view == 3);
    for (auto* c : afbList) c->setVisible (view == 4);
    for (auto& b : notchBtns) b.setVisible (view == 4);
    bandLockBtn.setVisible (view == 5);
    bandView.setVisible (view == 5);
    if (view == 3 || view == 4) outMeter.setVisible (true);
    inMeter.setVisible (view != 4);
    if (view == 5) outMeter.setVisible (true);
    if (view != 2) dkMeter.setVisible (false);

    if (view == 0)
    {
        inSel.setBounds (4, inSelY, w - 8, 22);
        amBox.setBounds (4, amBoxY, w - 8, 17);
        const int abW = juce::jmin (36, (w - 20) / 2);
        inA.setBounds (w / 2 - abW - 4, inABY, abW, 17);
        inB.setBounds (w / 2 + 4, inABY, abW, 17);
        inMeter.setBounds (2, Y (inMeterY), 40, Y (inMeterY + meterH) - Y (inMeterY));
        inValue.setBounds (4, Y (gainY) + 12, 36, 22);
        inKnob.setBounds (w - 50, Y (gainY), 46, 46);
        onBtn.setBounds (8, Y (onY), w - 16, 22);

        for (int i = 0; i < slotsPerRack; ++i)
        {
            const int y0 = Y (slotY + i * slotPitch);
            slots[i].setBounds (8, y0, w - 16, Y (slotY + i * slotPitch + slotH) - y0);
        }

        outSel.setBounds (4, Y (outSelY), w - 8, 22);
        outA.setBounds (w / 2 - abW - 4, Y (outABY), abW, 17);
        outB.setBounds (w / 2 + 4, Y (outABY), abW, 17);
        outMeter.setBounds (2, Y (outMeterY), 40, Y (outMeterY + meterH) - Y (outMeterY));
        outValue.setBounds (4, Y (outGainY) + 12, 36, 22);
        outKnob.setBounds (w - 50, Y (outGainY), 46, 46);
        muteBtn.setBounds (8, Y (muteY), w - 16, 22);
    }
    else if (view == 1)
    {
        amOn.setBounds (4, 48, w - 8, 34);
        amAuto.setBounds (4, 88, w - 8, 32);
        amMan.setBounds (4, 124, w - 8, 32);
        amMute.setBounds (4, 160, w - 8, 32);
        amWeight.setBounds (4, 200, w - 8, 40);
        inMeter.setBounds (2, 250, 40, 600 + extraH());
        amMeter.setBounds (46, 256, w - 52, 588 + extraH());
        muteBtn.setBounds (8, Y (muteY), w - 16, 22);
    }
    else if (view == 2)
    {
        dkVoice.setBounds (4, 48, w - 8, 40);
        dkDuck.setBounds (4, 94, w - 8, 40);
        inMeter.setBounds (2, 150, 40, 700 + extraH());
        dkMeter.setBounds (46, 156, w - 52, 688 + extraH());
        muteBtn.setBounds (8, Y (muteY), w - 16, 22);
    }
    else if (view == 3)
    {
        soloBtn.setBounds (4, 48, w - 8, 70);
        inMeter.setBounds (2, 136, 40, 714 + extraH());
        outMeter.setBounds (w / 2 + 2, 136, 40, 714 + extraH());
        muteBtn.setBounds (8, Y (muteY), w - 16, 22);
    }
    else if (view == 5)
    {
        bandLockBtn.setBounds (4, 48, w - 8, 34);
        bandView.setBounds (4, 90, w - 8, 300);
        inMeter.setBounds (2, 400, 40, 450 + extraH());
        outMeter.setBounds (w / 2 + 2, 400, 40, 450 + extraH());
        muteBtn.setBounds (8, Y (muteY), w - 16, 22);
    }
    else
    {
        afbOff.setBounds (4, 48, w - 8, 30);
        afbLive.setBounds (4, 84, w - 8, 30);
        afbFixed.setBounds (4, 120, w - 8, 30);
        for (int k = 0; k < 8; ++k) notchBtns[k].setBounds (4, 170 + k * 34, w - 8, 30);
        afbClear.setBounds (4, 452, w - 8, 26);
        outMeter.setBounds (2, 496, 40, 354 + extraH());
        muteBtn.setBounds (8, Y (muteY), w - 16, 22);
    }

    // Knobs de entrada e saída também nos modos AUTOMIX, DUCKER, SOLO, ANTI-MIC e BANDA AUTO (logo acima do MUTE)
    if (view != 0)
    {
        inKnob.setVisible (true);
        outKnob.setVisible (true);
        const int ks = juce::jmin (44, (w - 12) / 2);
        inKnob.setBounds (4, Y (muteY) - ks - 6, ks, ks);
        outKnob.setBounds (w - ks - 4, Y (muteY) - ks - 6, ks, ks);
    }
}

//==============================================================================
void BandAutoView::tick()
{
    auto& r = engine.getRack (rack);
    const bool o = engine.bandAutoOn.load(), l = r.bandLock.load(), h = r.bandHasRef.load(), a = r.bandActive.load();
    const float g = (o && ! l) ? r.bandGainDb.load() : 0.0f;
    bool changed = o != on || l != locked || h != ref || a != active || std::abs (g - gain) > 0.05f;
    gain = g;
    for (int b = 0; b < 6; ++b)
    {
        const float e = (o && ! l) ? r.bandEqDb[b].load() : 0.0f;
        if (std::abs (e - eq[b]) > 0.05f) changed = true;
        eq[b] = e;
    }
    on = o; locked = l; ref = h; active = a;
    if (changed) repaint();
}

void BandAutoView::paint (juce::Graphics& g)
{
    const auto col = Colours::bandauto;
    auto r = getLocalBounds();
    const int w = r.getWidth();

    // estado
    g.setFont (uiFont (11.0f, true));
    juce::String status = ! ref ? "SEM REF" : locked ? "TRAVADO" : ! on ? "AUTO OFF" : active ? "CORRIGINDO" : "PARADO";
    g.setColour (! ref ? Colours::textDim : locked ? Colours::warn : on && active ? col : Colours::textDim);
    g.drawFittedText (status, 0, 0, w, 16, juce::Justification::centred, 1);

    // volume: barra horizontal centrada em 0 (-9 .. +3)
    g.setColour (Colours::textDim);
    g.setFont (uiFont (10.0f));
    g.drawText ("VOLUME", 0, 22, w, 12, juce::Justification::centred);
    juce::Rectangle<int> gb (2, 38, w - 4, 26);
    g.setColour (juce::Colour (0xff060608));
    g.fillRect (gb);
    const float zeroX = gb.getX() + gb.getWidth() * (9.0f / 12.0f);
    const float gx = gb.getX() + gb.getWidth() * ((juce::jlimit (-9.0f, 3.0f, gain) + 9.0f) / 12.0f);
    g.setColour (col.withAlpha (on && ! locked ? 0.9f : 0.3f));
    g.fillRect (juce::Rectangle<float> (juce::jmin (zeroX, gx), (float) gb.getY() + 2, std::abs (gx - zeroX) + 1.0f, (float) gb.getHeight() - 4));
    g.setColour (Colours::text.withAlpha (0.5f));
    g.drawVerticalLine ((int) zeroX, (float) gb.getY(), (float) gb.getBottom());
    g.setColour (Colours::text);
    g.setFont (uiFont (12.0f, true));
    g.drawText ((gain > 0.05f ? "+" : "") + juce::String (gain, 1) + " dB", gb, juce::Justification::centred);

    // EQ: 6 barras verticais centradas em 0 (+-4 dB)
    g.setColour (Colours::textDim);
    g.setFont (uiFont (10.0f));
    g.drawText ("TIMBRE (EQ)", 0, 74, w, 12, juce::Justification::centred);
    juce::Rectangle<int> eb (2, 90, w - 4, r.getHeight() - 90 - 16);
    g.setColour (juce::Colour (0xff060608));
    g.fillRect (eb);
    const float midY = eb.getCentreY();
    g.setColour (Colours::text.withAlpha (0.3f));
    g.drawHorizontalLine ((int) midY, (float) eb.getX(), (float) eb.getRight());
    const float bw = eb.getWidth() / 6.0f;
    const char* names[] = { "G", "MG", "M", "P", "B", "AR" };
    for (int b = 0; b < 6; ++b)
    {
        const float y = midY - (juce::jlimit (-4.0f, 4.0f, eq[b]) / 4.0f) * (eb.getHeight() * 0.5f - 2.0f);
        const float x = eb.getX() + b * bw + 2.0f;
        g.setColour (col.withAlpha (on && ! locked ? 0.9f : 0.3f));
        g.fillRect (juce::Rectangle<float> (x, juce::jmin (y, midY), bw - 4.0f, std::abs (y - midY) + 1.0f));
        g.setColour (Colours::textDim);
        g.setFont (uiFont (9.0f));
        g.drawText (names[b], (int) (eb.getX() + b * bw), eb.getBottom() + 2, (int) bw, 12, juce::Justification::centred);
    }
}

void RackStrip::layoutCompact()
{
    const int w = getWidth(), h = getHeight();
    nameBtn.setBounds (2, 2, w - 4, 26);
    const int knobH = juce::jlimit (0, 34, (h - 30 - 32 - slotsPerRack * 12) );   // linha dos knobs ENT / SAÍ
    const int slotHc = juce::jmax (12, (h - 30 - 32 - knobH) / slotsPerRack);
    for (int i = 0; i < slotsPerRack; ++i)
        slots[i].setBounds (2, 30 + i * slotHc, w - 12, slotHc);
    miniMeter.setBounds (w - 8, 30, 6, slotHc * slotsPerRack);
    const int ky = 30 + slotHc * slotsPerRack + 2;
    inKnob.setVisible (knobH >= 20);
    outKnob.setVisible (knobH >= 20);
    inKnob.setBounds (w / 4 - knobH / 2, ky, knobH, knobH);
    outKnob.setBounds (3 * w / 4 - knobH / 2, ky, knobH, knobH);
    const int by = ky + knobH;
    onBtn.setBounds (2, by, (w - 4) / 2, h - by - 2);
    muteBtn.setBounds (2 + (w - 4) / 2, by, (w - 4) / 2, h - by - 2);
}

} // namespace mav
