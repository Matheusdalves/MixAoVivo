// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "SetupPage.h"
#include "Panels.h"

namespace mav
{

static constexpr int leftW = 150;

namespace SU
{
    const juce::Colour panel { 0xff0f0f12 }, label { 0xffe8e8ec }, dim { 0xff85858a };
    const juce::Colour field { 0xff151517 }, fieldBorder { 0xff2c2c34 }, darkBorder { 0xff38383d };
}

static void styleLeft (Btn& b)
{
    b.offColour = juce::Colour (0xff0b0b0d);
    b.onColour = juce::Colour (0xff1a2350);
    b.border = juce::Colour (0xff2c2c34);
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.textColour = juce::Colour (0xffd8d8dc);
    b.fontSize = 15.0f;
    b.corner = 7.0f;
}

/** Botão preto com borda clara (SCAN, LOGS, IMPORT...). */
static void styleSmall (Btn& b, float font = 14.0f)
{
    b.offColour = juce::Colours::black;
    b.border = juce::Colour (0xff34343c);
    b.textColour = juce::Colour (0xffe0e0e4);
    b.bold = false;
    b.fontSize = font;
    b.corner = 7.0f;
}

/** Caixa de escolha (texto + setinha). */
static void styleField (Btn& b, bool light, float font = 14.0f, bool arrow = true)
{
    b.offColour = SU::field;
    b.border = light ? SU::fieldBorder : SU::darkBorder;
    b.textColour = juce::Colour (0xffd8d8dc);
    b.bold = false;
    b.fontSize = font;
    b.corner = 7.0f;
    b.chevron = arrow;
    b.just = juce::Justification::centredLeft;
}

static juce::File logFile()
{
    return juce::FileLogger::getSystemLogFileFolder()
   #if JUCE_MAC
              .getChildFile ("MixAoVivo")
   #else
              .getChildFile ("MixAoVivo")
   #endif
              .getChildFile ("MixAoVivo.log");
}

//==============================================================================
void SetupPage::Tick::paint (juce::Graphics& g)
{
    const auto box = juce::Rectangle<float> (0.5f, 0.5f, 30.0f, 30.0f);
    g.setColour (juce::Colour (0xff111113));
    g.fillRoundedRectangle (box, 7.0f);
    g.setColour (on ? Colours::accent : juce::Colour (0xff3d3d42));
    g.drawRoundedRectangle (box, 7.0f, on ? 1.6f : 1.2f);
    if (on)
    {
        g.setColour (Colours::accent);
        if (radio)
            g.fillEllipse (box.withSizeKeepingCentre (12.0f, 12.0f));
        else
        {
            juce::Path p;
            p.startNewSubPath (8.5f, 15.5f);
            p.lineTo (13.5f, 21.0f);
            p.lineTo (23.0f, 9.0f);
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    g.setColour (isEnabled() ? SU::label : SU::label.withAlpha (0.4f));
    g.setFont (uiFont (15.0f));
    g.drawText (text, labelX, 0, getWidth() - labelX, 31, juce::Justification::centredLeft);
}

//==============================================================================
SetupPage::SetupPage (UIHost& h) : host (h)
{
    for (auto* b : { &audioBtn, &settingsBtn, &quitBtn }) { styleLeft (*b); addAndMakeVisible (b); }
    audioBtn.onClick = [this] { setMode (0); };
    settingsBtn.onClick = [this] { setMode (1); };
    quitBtn.onClick = [] { confirm ("QUIT", "Fechar o Mix Ao Vivo?", [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }); };

    // ---------------- AUDIO SETUP ----------------
    styleField (deviceBox, true);
    styleField (rateBox, true);
    styleField (bufferBox, true, 14.0f, false);
    styleSmall (panelBtn);
    for (auto* b : { &deviceBox, &panelBtn, &rateBox, &bufferBox }) addChildComponent (b);
    deviceBox.onClick = [this] { if (! host.isLocked()) deviceMenu(); };
    rateBox.onClick = [this] { if (! host.isLocked()) rateMenu(); };
    bufferBox.onClick = [this] { if (! host.isLocked()) bufferMenu(); };
    bufferBox.setTooltip ("Buffer (amostras). Em ASIO, alguns drivers só mudam pelo OPEN CONTROL PANEL."_t);
    panelBtn.onClick = [this]
    {
        auto& dm = host.engine.getDeviceManager();
        if (auto* d = dm.getCurrentAudioDevice(); d != nullptr && d->hasControlPanel())
            if (d->showControlPanel())
            {
                dm.closeAudioDevice();
                dm.restartLastAudioDevice();
            }
        host.refreshAll();
    };

    for (int i = 0; i < 5; ++i)
    {
        auto* t = ctrlTiles.add (new Btn());
        t->offColour = juce::Colour (0xff1e1e20);
        t->textColour = juce::Colour (0xff6b6b70);
        t->corner = 0.0f;
        t->onClick = [this, i] { if (! host.isLocked()) controllerMenu (i); };
        t->setTooltip ("Controlador MIDI (Program Change chama snapshots; MIDI learn nas User Keys)");
        addChildComponent (t);
    }

    // ---------------- SETTINGS ----------------
    const int counts[] = { 4, 8, 16, 32, 64 };
    for (int i = 0; i < 5; ++i)
    {
        auto* t = rackTicks.add (new Tick (juce::String (counts[i]) + " RACKS", false));
        const int n = counts[i];
        t->onClick = [this, n] { setRackCount (n); };
        addChildComponent (t);
    }
    auto& st = host.settings;
    autoScale.onClick = [this, &st] { st.autoScaling = ! st.autoScaling; changed(); };
    prevSession.onClick = [this, &st] { st.startup = 0; changed(); };
    emptySession.onClick = [this, &st] { st.startup = 1; changed(); };
    lastState.onClick = [this, &st] { st.lastState = ! st.lastState; changed(); };
    lastState.setTooltip ("Ligado: abre o estado mais recente (com mudanças não salvas). Desligado: abre o arquivo do show como foi salvo."_t);
    lockLive.onClick = [this, &st] { st.lockLive = ! st.lockLive; changed(); };
    lockLive.setTooltip ("LOCK bloqueia a edição (racks, plugins, ganhos, patch)"_t);
    lockSnap.onClick = [this, &st] { st.lockSnapshots = ! st.lockSnapshots; changed(); };
    lockSnap.setTooltip ("LOCK também bloqueia recall e store de snapshots"_t);
    lockUnatt.onClick = [this, &st] { st.lockUnattended = ! st.lockUnattended; changed(); };
    lockUnatt.setTooltip ("LOCK trava tudo: edição, snapshots, troca de página e user keys"_t);
    lockPwd.onClick = [this, &st]
    {
        if (st.lockPassword) { st.lockPassword = false; changed(); return; }
        askText ("PASSWORD", "Senha para destravar o LOCK:", st.password, [this] (const juce::String& t)
        {
            if (t.isEmpty()) return;
            host.settings.password = t;
            host.settings.lockPassword = true;
            changed();
        });
    };
    alignOut.onClick = [this, &st] { st.alignOutputs = ! st.alignOutputs; changed(); };
    alignOut.setTooltip ("Ao escolher a entrada A/B de um rack, a saída A/B vai para o mesmo canal"_t);
    histEvery.onClick = [this, &st] { st.historyEvery = ! st.historyEvery; changed(); };
    histEvery.setTooltip ("Guarda uma cópia do show no histórico a cada N minutos (o autosave do estado atual é sempre feito)"_t);
    histOnStore.onClick = [this, &st] { st.historyOnStore = ! st.historyOnStore; changed(); };
    histWarn.onClick = [this, &st] { st.historyWarnings = ! st.historyWarnings; changed(); };
    histWarn.setTooltip ("Pergunta antes de voltar o show para uma cópia do histórico"_t);
    alignAll.onClick = [this, &st] { st.alignAll = true; changed(); };
    alignGroups.onClick = [this, &st] { st.alignAll = false; changed(); };
    warnDel.onClick = [this, &st] { st.warnDeleteSnapshot = ! st.warnDeleteSnapshot; changed(); };
    patchWarn.onClick = [this, &st] { st.patchWarnings = ! st.patchWarnings; changed(); };
    patchWarn.setTooltip ("Avisa quando a entrada/saída escolhida já é usada por outro rack"_t);
    logging.onClick = [this, &st] { st.logging = ! st.logging; changed(); };

    for (auto* t : { &autoScale, &prevSession, &lastState, &emptySession, &lockLive, &lockSnap, &lockUnatt, &lockPwd, &alignOut,
                     &histEvery, &histOnStore, &histWarn, &alignAll, &alignGroups, &warnDel, &patchWarn, &logging })
        addChildComponent (t);

    styleField (clipThr, false, 13.0f);
    styleField (clipHold, false, 13.0f);
    styleField (histMin, false, 13.0f);
    for (auto* b : { &scanBtn, &logsBtn, &diagBtn, &importBtn, &exportBtn, &clearKeysBtn }) styleSmall (*b);
    for (auto* b : { &clipThr, &clipHold, &histMin, &scanBtn, &logsBtn, &diagBtn, &importBtn, &exportBtn, &clearKeysBtn }) addChildComponent (b);

    clipThr.onClick = [this]
    {
        const float v[] = { 0.0f, -0.5f, -1.0f, -2.0f, -3.0f, -6.0f };
        juce::StringArray items;
        int cur = 0;
        for (int i = 0; i < 6; ++i) { items.add (juce::String (v[i], v[i] == (int) v[i] ? 0 : 1) + " dB"); if (std::abs (v[i] - host.settings.clipThresholdDb) < 0.01f) cur = i; }
        choiceMenu (clipThr, items, cur, [this, v] (int i) { host.settings.clipThresholdDb = v[i]; changed(); });
    };
    clipHold.onClick = [this]
    {
        const int v[] = { 1, 2, 3, 5, 10, 0 };
        juce::StringArray items { "1 s", "2 s", "3 s", "5 s", "10 s", "Até clicar"_t };
        int cur = 1;
        for (int i = 0; i < 6; ++i) if (v[i] == host.settings.clipHoldSec) cur = i;
        choiceMenu (clipHold, items, cur, [this, v] (int i) { host.settings.clipHoldSec = v[i]; changed(); });
    };
    histMin.onClick = [this]
    {
        const int v[] = { 1, 2, 5, 10, 15, 30, 60 };
        juce::StringArray items;
        int cur = 2;
        for (int i = 0; i < 7; ++i) { items.add (juce::String (v[i])); if (v[i] == host.settings.historyMinutes) cur = i; }
        choiceMenu (histMin, items, cur, [this, v] (int i) { host.settings.historyMinutes = v[i]; changed(); });
    };
    scanBtn.onClick = [this] { host.showPluginManager(); };
    scanBtn.setTooltip ("Procurar plugins novos e gerenciar a lista"_t);
    logsBtn.onClick = []
    {
        const auto f = logFile();
        if (f.existsAsFile()) f.startAsProcess();
        else f.getParentDirectory().revealToUser();
    };
    diagBtn.onClick = [this] { showDiagnostics(); };

    addChildComponent (speedEdit);
    speedEdit.setFont (uiFont (13.0f));
    speedEdit.setInputRestrictions (6, "0123456789.,");
    speedEdit.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111113));
    speedEdit.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff202022));
    speedEdit.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent.withAlpha (0.6f));
    speedEdit.setColour (juce::TextEditor::textColourId, SU::label);
    speedEdit.setIndents (6, 7);
    auto commitSpeed = [this]
    {
        const float v = juce::jlimit (300.0f, 400.0f, speedEdit.getText().replaceCharacter (',', '.').getFloatValue());
        if (v > 0.0f && std::abs (v - host.settings.speedOfSound) > 0.001f) { host.settings.speedOfSound = v; changed(); }
        else refresh();
    };
    speedEdit.onReturnKey = commitSpeed;
    speedEdit.onFocusLost = commitSpeed;
    speedEdit.setTooltip ("Velocidade do som (m/s) para os Latency Groups em metros");

    // USER KEY ASSIGNMENTS
    for (int i = 0; i < 16; ++i)
    {
        auto* n = keyNum.add (new Btn (juce::String (i + 1)));
        styleSmall (*n, 13.0f);
        n->offColour = SU::field;
        n->border = SU::fieldBorder;
        n->setInterceptsMouseClicks (false, false);

        auto* t = keyTrig.add (new Btn ("None"));
        styleField (*t, false, 13.0f, false);
        t->offColour = juce::Colour (0xff1e1e20);
        t->just = juce::Justification::centred;
        t->onClick = [this, i] { if (! host.isLocked()) triggerMenu (i); };
        t->setTooltip ("Atalho: tecla do teclado ou MIDI (clique para aprender)");

        auto* a = keyAction.add (new Btn ("None"));
        styleField (*a, false, 13.0f, true);
        a->offColour = juce::Colour (0xff1e1e20);
        a->just = juce::Justification::centred;
        a->onClick = [this, i] { if (! host.isLocked()) showUserKeyMenu (host, i, keyAction[i]); };

        for (auto* c : { n, t, a }) addChildComponent (c);
    }
    importBtn.onClick = [this] { if (! host.isLocked()) importKeys(); };
    exportBtn.onClick = [this] { exportKeys(); };
    clearKeysBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("CLEAR ALL", "Apagar todas as 16 user keys?", [this]
        {
            for (auto& k : host.show.userKeys) k = UserKey();
            host.show.markDirty();
            host.refreshAll();
        });
    };

    setMode (0);
}

SetupPage::~SetupPage() = default;

//==============================================================================
void SetupPage::setMode (int m)
{
    mode = m;
    const bool audio = m == 0, set = m == 1;
    for (auto* c : std::initializer_list<juce::Component*> { &deviceBox, &panelBtn, &rateBox, &bufferBox })
        c->setVisible (audio);
    for (auto* t : ctrlTiles) t->setVisible (audio);

    for (auto* t : rackTicks) t->setVisible (set);
    for (auto* c : std::initializer_list<juce::Component*> { &autoScale, &prevSession, &lastState, &emptySession, &lockLive, &lockSnap, &lockUnatt,
                                                              &lockPwd, &alignOut, &histEvery, &histOnStore, &histWarn, &alignAll, &alignGroups,
                                                              &warnDel, &patchWarn, &logging, &clipThr, &clipHold, &histMin, &scanBtn, &logsBtn,
                                                              &diagBtn, &importBtn, &exportBtn, &clearKeysBtn, &speedEdit })
        c->setVisible (set);
    for (int i = 0; i < 16; ++i) { keyNum[i]->setVisible (set); keyTrig[i]->setVisible (set); keyAction[i]->setVisible (set); }
    refresh();
}

void SetupPage::changed()
{
    host.applySettings();   // grava, aplica e chama refreshAll()
}

void SetupPage::setRackCount (int n)
{
    if (n == host.settings.rackCount) return;
    juce::StringArray hidden;
    for (int i = n; i < maxRacks; ++i)
        if (host.engine.getRack (i).used.load()) hidden.add (juce::String (i + 1));
    auto apply = [this, n] { host.settings.rackCount = n; changed(); };
    if (hidden.isEmpty()) apply();
    else
        confirm ("CONFIGURATION", "Os racks " + hidden.joinIntoString (", ") + " estão em uso e vão sumir da tela (continuam processando áudio). Continuar?"_t, apply);
}

juce::StringArray SetupPage::controllerIds() const
{
    juce::StringArray ids;
    for (auto& id : host.engine.enabledMidiInputs)
        if (id != "*" && id.isNotEmpty()) ids.add (id);
    return ids;
}

//==============================================================================
void SetupPage::refresh()
{
    audioBtn.setOn (mode == 0);
    settingsBtn.setOn (mode == 1);

    if (mode == 0)
    {
        auto& dm = host.engine.getDeviceManager();
        auto* d = dm.getCurrentAudioDevice();
        deviceBox.setButtonText ("    " + (d != nullptr ? d->getName() : juce::String ("(nenhuma interface)")));
        panelBtn.setEnabled (d != nullptr && d->hasControlPanel());
        rateBox.setButtonText ("    " + (d != nullptr ? juce::String (juce::roundToInt (d->getCurrentSampleRate())) + " Hz" : juce::String ("-")));
        bufferBox.setButtonText ("    " + (d != nullptr ? juce::String (d->getCurrentBufferSizeSamples()) : juce::String ("-")));

        const auto ids = controllerIds();
        const auto devs = juce::MidiInput::getAvailableDevices();
        for (int i = 0; i < ctrlTiles.size(); ++i)
        {
            auto* t = ctrlTiles[i];
            if (i < ids.size())
            {
                juce::String name = ids[i];
                bool present = false;
                for (auto& dv : devs) if (dv.identifier == ids[i]) { name = dv.name; present = true; }
                t->setButtonText (name);
                t->subText = present ? "MIDI" : "DESCONECTADO";
                t->fontSize = 15.0f;
                t->bold = false;
                t->textColour = present ? SU::label : SU::dim;
            }
            else
            {
                t->setButtonText ("+");
                t->subText = {};
                t->fontSize = 54.0f;
                t->bold = false;
                t->textColour = juce::Colour (0xff5f5f64);
            }
            t->repaint();
        }
        repaint();
        return;
    }

    auto& st = host.settings;
    const int counts[] = { 4, 8, 16, 32, 64 };
    for (int i = 0; i < 5; ++i) { rackTicks[i]->on = st.rackCount == counts[i]; rackTicks[i]->radio = true; }
    autoScale.on = st.autoScaling;
    prevSession.on = st.startup == 0;
    emptySession.on = st.startup == 1;
    lastState.on = st.lastState;
    lastState.setEnabled (st.startup == 0);
    lockLive.on = st.lockLive;
    lockSnap.on = st.lockSnapshots;
    lockUnatt.on = st.lockUnattended;
    lockPwd.on = st.lockPassword;
    alignOut.on = st.alignOutputs;
    histEvery.on = st.historyEvery;
    histOnStore.on = st.historyOnStore;
    histWarn.on = st.historyWarnings;
    alignAll.on = st.alignAll;
    alignGroups.on = ! st.alignAll;
    warnDel.on = st.warnDeleteSnapshot;
    patchWarn.on = st.patchWarnings;
    logging.on = st.logging;

    clipThr.setButtonText ("    " + juce::String (st.clipThresholdDb, st.clipThresholdDb == (int) st.clipThresholdDb ? 0 : 1));
    clipHold.setButtonText ("    " + (st.clipHoldSec > 0 ? juce::String (st.clipHoldSec) : juce::String ("INF")));
    histMin.setButtonText ("    " + juce::String (st.historyMinutes));
    histMin.setEnabled (st.historyEvery);
    if (! speedEdit.hasKeyboardFocus (true))
        speedEdit.setText (juce::String (st.speedOfSound, 1), juce::dontSendNotification);

    for (int i = 0; i < 16; ++i)
    {
        const auto& k = host.show.userKeys[(size_t) i];
        const bool learning = host.learningKey == i || host.learningMidi == i;
        juce::String trig = k.keyPress.isNotEmpty() ? k.keyPress : (k.midi >= 0 ? midiTriggerName (k.midi) : juce::String ("None"));
        if (learning) trig = host.learningMidi == i ? "MIDI..." : "Tecla...";
        keyTrig[i]->setButtonText (trig);
        keyTrig[i]->setTooltip (juce::String ("Tecla: ") + (k.keyPress.isNotEmpty() ? k.keyPress : juce::String ("---")) + "   MIDI: " + midiTriggerName (k.midi));
        keyTrig[i]->offColour = learning ? juce::Colour (0xff4a3a10) : juce::Colour (0xff1e1e20);
        const auto label = userKeyLabel (host.show, k);
        keyAction[i]->setButtonText (k.action == KeyAction::None ? juce::String ("None") : label);
        keyTrig[i]->repaint();
        keyAction[i]->repaint();
    }
    for (auto* c : getChildren()) if (dynamic_cast<Tick*> (c) != nullptr) c->repaint();
    repaint();
}

//==============================================================================
void SetupPage::choiceMenu (Btn& anchor, const juce::StringArray& items, int current, std::function<void (int)> chosen)
{
    if (host.isLocked()) return;
    juce::PopupMenu m;
    for (int i = 0; i < items.size(); ++i) m.addItem (i + 1, items[i], true, i == current);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anchor).withMinimumWidth (anchor.getWidth()),
                     [chosen] (int r) { if (r > 0) chosen (r - 1); });
}

void SetupPage::deviceMenu()
{
    auto& dm = host.engine.getDeviceManager();
    juce::PopupMenu m;
    deviceItems.clear();
    const auto* cur = dm.getCurrentAudioDevice();
    for (auto* type : dm.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        const auto names = type->getDeviceNames (false);
        if (names.isEmpty()) continue;
        m.addSectionHeader (type->getTypeName());
        for (auto& n : names)
        {
            deviceItems.push_back ({ type->getTypeName(), n });
            m.addItem ((int) deviceItems.size(), n, true, cur != nullptr && cur->getName() == n && dm.getCurrentAudioDeviceType() == type->getTypeName());
        }
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&deviceBox).withMinimumWidth (deviceBox.getWidth()), [this] (int r)
    {
        if (r < 1 || r > (int) deviceItems.size()) return;
        const auto [typeName, devName] = deviceItems[(size_t) (r - 1)];
        auto& dm2 = host.engine.getDeviceManager();
        dm2.setCurrentAudioDeviceType (typeName, true);
        auto setup = dm2.getAudioDeviceSetup();
        setup.outputDeviceName = devName;
        setup.inputDeviceName = {};
        for (auto* type : dm2.getAvailableDeviceTypes())
            if (type->getTypeName() == typeName)
            {
                const auto ins = type->getDeviceNames (true);
                if (ins.contains (devName)) setup.inputDeviceName = devName;
                else if (! ins.isEmpty()) setup.inputDeviceName = ins[juce::jmax (0, type->getDefaultDeviceIndex (true))];
            }
        setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
        const auto err = dm2.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "AUDIO DEVICE", err);
        host.engine.enableAllChannels();
        host.refreshAll();
    });
}

void SetupPage::rateMenu()
{
    auto& dm = host.engine.getDeviceManager();
    auto* d = dm.getCurrentAudioDevice();
    if (d == nullptr) return;
    const auto rates = d->getAvailableSampleRates();
    juce::StringArray items;
    int cur = -1;
    for (int i = 0; i < rates.size(); ++i)
    {
        items.add (juce::String (juce::roundToInt (rates[i])) + " Hz");
        if (std::abs (rates[i] - d->getCurrentSampleRate()) < 1.0) cur = i;
    }
    choiceMenu (rateBox, items, cur, [this, rates] (int i)
    {
        auto& dm2 = host.engine.getDeviceManager();
        auto setup = dm2.getAudioDeviceSetup();
        setup.sampleRate = rates[i];
        dm2.setAudioDeviceSetup (setup, true);
        host.refreshAll();
    });
}

void SetupPage::bufferMenu()
{
    auto& dm = host.engine.getDeviceManager();
    auto* d = dm.getCurrentAudioDevice();
    if (d == nullptr) return;
    const auto sizes = d->getAvailableBufferSizes();
    juce::StringArray items;
    int cur = -1;
    for (int i = 0; i < sizes.size(); ++i)
    {
        items.add (juce::String (sizes[i]) + "   (" + juce::String (sizes[i] * 1000.0 / juce::jmax (1.0, d->getCurrentSampleRate()), 1) + " ms)");
        if (sizes[i] == d->getCurrentBufferSizeSamples()) cur = i;
    }
    choiceMenu (bufferBox, items, cur, [this, sizes] (int i)
    {
        auto& dm2 = host.engine.getDeviceManager();
        auto setup = dm2.getAudioDeviceSetup();
        setup.bufferSize = sizes[i];
        dm2.setAudioDeviceSetup (setup, true);
        host.refreshAll();
    });
}

void SetupPage::controllerMenu (int tile)
{
    const auto ids = controllerIds();
    const auto devs = juce::MidiInput::getAvailableDevices();
    juce::PopupMenu m;
    if (tile < ids.size())
    {
        m.addSectionHeader ("CONTROLLER " + juce::String (tile + 1));
        m.addItem (1, "Remover"_t);
    }
    else
    {
        m.addSectionHeader ("ADICIONAR CONTROLADOR MIDI");
        int n = 0;
        for (int i = 0; i < devs.size(); ++i)
            if (! ids.contains (devs[i].identifier)) { m.addItem (100 + i, devs[i].name); ++n; }
        if (n == 0) m.addItem (-1, "(nenhuma entrada MIDI livre)", false);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (ctrlTiles[tile]), [this, tile, ids, devs] (int r)
    {
        auto list = ids;
        if (r == 1) list.remove (tile);
        else if (r >= 100 && r - 100 < devs.size()) list.add (devs[r - 100].identifier);
        else return;
        host.engine.setMidiInputsEnabled (list);
        host.props.getUserSettings()->setValue ("midiInputs", list.joinIntoString ("\n"));
        host.refreshAll();
    });
}

void SetupPage::triggerMenu (int key)
{
    const auto& k = host.show.userKeys[(size_t) key];
    juce::PopupMenu m;
    m.addSectionHeader ("USER KEY " + juce::String (key + 1));
    m.addItem (1, "Tecla: " + (k.keyPress.isNotEmpty() ? k.keyPress : juce::String ("---")) + "   (aperte a tecla depois)");
    m.addItem (2, "MIDI: " + midiTriggerName (k.midi) + "   (MIDI learn)");
    m.addSeparator();
    m.addItem (3, "Limpar tecla e MIDI");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keyTrig[key]), [this, key] (int r)
    {
        if (r == 1) host.learnKey (key);
        else if (r == 2) host.learnMidi (key);
        else if (r == 3)
        {
            auto& uk = host.show.userKeys[(size_t) key];
            uk.keyPress.clear();
            uk.midi = -1;
            host.show.markDirty();
        }
        host.refreshAll();
    });
}

void SetupPage::exportKeys()
{
    chooser = std::make_unique<juce::FileChooser> ("Exportar user keys", host.getShowsFolder().getChildFile ("UserKeys.xml"), "*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            juce::XmlElement root ("USERKEYS");
            for (auto& k : host.show.userKeys)
            {
                auto* e = root.createNewChildElement ("KEY");
                e->setAttribute ("action", (int) k.action);
                e->setAttribute ("param", k.param);
                e->setAttribute ("label", k.label);
                e->setAttribute ("key", k.keyPress);
                e->setAttribute ("midi", k.midi);
            }
            if (! root.writeTo (f.withFileExtension ("xml")))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "EXPORT", "Não foi possível salvar o arquivo."_t);
        });
}

void SetupPage::importKeys()
{
    chooser = std::make_unique<juce::FileChooser> ("Importar user keys", host.getShowsFolder(), "*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto xml = juce::XmlDocument::parse (fc.getResult());
            if (xml == nullptr || ! xml->hasTagName ("USERKEYS"))
            {
                if (fc.getResult() != juce::File())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "IMPORT", "Arquivo de user keys inválido."_t);
                return;
            }
            int i = 0;
            for (auto* e : xml->getChildWithTagNameIterator ("KEY"))
            {
                if (i >= 16) break;
                auto& k = host.show.userKeys[(size_t) i++];
                k.action = (KeyAction) juce::jlimit (0, (int) KeyAction::NumActions - 1, e->getIntAttribute ("action"));
                k.param = e->getIntAttribute ("param");
                k.label = e->getStringAttribute ("label");
                k.keyPress = e->getStringAttribute ("key");
                k.midi = e->getIntAttribute ("midi", -1);
            }
            host.show.markDirty();
            host.refreshAll();
        });
}

void SetupPage::showDiagnostics()
{
    auto& e = host.engine;
    int used = 0, plugins = 0;
    for (int i = 0; i < maxRacks; ++i) { used += e.getRack (i).used.load() ? 1 : 0; plugins += e.getRack (i).countPlugins(); }
    juce::String t;
    t << "Mix Ao Vivo " << juce::JUCEApplication::getInstance()->getApplicationVersion() << "\n"
      << juce::SystemStats::getOperatingSystemName() << "  |  " << juce::SystemStats::getNumCpus() << " CPUs\n\n"
      << "Interface: " << e.getDeviceDescription() << "\n"
      << "Latência ida e volta: "_t << juce::String (e.getRoundTripLatencyMs(), 2) << " ms\n"
      << "CPU do áudio: "_t << juce::String (e.getCpuUsage() * 100.0, 1) << " %\n"
      << "Xruns (falhas de buffer): " << e.getXRunCount() << "\n\n"
      << "Racks em uso: " << used << "  |  Plugins carregados: " << plugins << "\n"
      << "Plugins na lista: " << (int) host.getCatalog().getEntries().size() << "\n"
      << "Entradas MIDI ativas: " << controllerIds().size() << "\n\n"
      << "Log: " << logFile().getFullPathName();
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "DIAGNOSTICS", t);
}

//==============================================================================
void SetupPage::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);
    g.setColour (juce::Colour (0xff0e0e10));
    fillCard (g, 0, 0, leftW - 4, getHeight());
    g.setColour (juce::Colour (0xff2b2b2d));
    drawCard (g, 0, 0, leftW - 4, getHeight());
    drawCard (g, leftW, 0, getWidth() - leftW, getHeight());

    auto text = [&g] (const juce::String& s, int x, int cy, float size, int w = 500, juce::Justification j = juce::Justification::centredLeft)
    {
        g.setFont (uiFont (size));
        g.drawText (s, x, cy - 13, w, 26, j);
    };

    if (mode == 0)
    {
        g.setColour (SU::panel);
        fillCard (g, 163, 33, 1168, 710 + juce::jmax (0, getHeight() - 945));
        fillCard (g, 1351, 33, getWidth() - 1351 - 9, getHeight() - 33);
        g.setColour (SU::label);
        text ("AUDIO DEVICE", 199, 160, 22.0f);
        text ("DEVICE", 199, 230, 16.0f);
        text ("SAMPLE RATE", 199, 387, 16.0f);
        text ("BUFFER SIZE", 544, 387, 16.0f);
        text ("CONTROLLERS", 199, 768 + juce::jmax (0, getHeight() - 945), 22.0f);
        g.setColour (juce::Colour (0xff2d2d2f));
        g.fillRect (376, 765 + juce::jmax (0, getHeight() - 945), 1331 - 376, 2);
        return;
    }

    g.setColour (SU::panel);
    for (auto r : { juce::Rectangle<int> (163, 33, 366, 405), { 163, 449, 366, 176 }, { 163, 639, 366, 306 },
                    { 541, 33, 415, 245 }, { 541, 288, 415, 256 }, { 541, 556, 415, 182 }, { 541, 749, 415, 196 },
                    { 966, 33, 417, 282 }, { 966, 325, 417, 294 }, { 966, 630, 417, 315 },
                    { 1393, 33, getWidth() - 1393 - 9, 912 } })
        fillCard (g, r);

    g.setColour (SU::label);
    text ("CONFIGURATION", 200, 82, 18.0f);
    text ("DISPLAY", 200, 491, 18.0f);
    text ("STARTUP SESSION", 200, 709, 18.0f);
    text ("SECURITY LOCK", 597, 82, 18.0f);
    text ("METER CLIP", 597, 345, 18.0f);
    text ("PLUGINS", 597, 619, 18.0f);
    text ("A/B INPUTS & OUTPUTS", 597, 793, 18.0f);
    text ("HISTORY", 997, 82, 18.0f);
    text ("LATENCY GROUP SETTINGS", 997, 380, 18.0f);
    text ("TROUBLESHOOTING", 997, 696, 18.0f);
    text ("USER KEY ASSIGNMENTS", 1424, 82, 18.0f);

    text ("CLIP THRESHOLD", 597, 381, 15.0f);
    text ("CLIP HOLD", 597, 422, 15.0f, 119, juce::Justification::centredRight);
    text ("UPDATE PLUGINS LIST", 597, 654, 15.0f);
    text ("MINUTES", 1301, 142, 15.0f);
    text ("SPEED OF SOUND", 997, 528, 15.0f);
    text ("(Meters / Seconds)", 997, 546, 15.0f);
}

void SetupPage::resized()
{
    audioBtn.setBounds (12, 42, 120, 68);
    settingsBtn.setBounds (12, 128, 120, 68);
    quitBtn.setBounds (12, 870 + juce::jmax (0, getHeight() - 945), 120, 68);   // QUIT na base

    // ---- AUDIO SETUP ----
    deviceBox.setBounds (199, 245, 571, 37);
    panelBtn.setBounds (832, 245, 227, 37);
    rateBox.setBounds (199, 402, 224, 37);
    bufferBox.setBounds (546, 402, 224, 37);
    const int tx[] = { 189, 424, 659, 893, 1127 };
    for (int i = 0; i < ctrlTiles.size(); ++i) ctrlTiles[i]->setBounds (tx[i], 796 + juce::jmax (0, getHeight() - 945), 205, 131);

    // ---- SETTINGS ----
    const int ry[] = { 125, 180, 234, 288, 343 };
    for (int i = 0; i < 5; ++i) rackTicks[i]->setBounds (200, ry[i], 300, 31);
    autoScale.setBounds (200, 517, 300, 31);
    prevSession.setBounds (200, 748, 300, 31);
    lastState.setBounds (247, 790, 250, 31);
    emptySession.setBounds (200, 831, 300, 31);

    lockLive.setBounds (598, 125, 160, 31);
    lockSnap.setBounds (763, 125, 180, 31);
    lockUnatt.setBounds (598, 168, 160, 31);
    lockPwd.setBounds (763, 168, 180, 31);
    clipThr.setBounds (732, 367, 110, 27);
    clipHold.setBounds (732, 408, 110, 27);
    scanBtn.setBounds (766, 641, 93, 28);
    alignOut.setBounds (598, 821, 340, 31);

    histEvery.setBounds (995, 126, 180, 31);
    histMin.setBounds (1182, 126, 110, 28);
    histOnStore.setBounds (995, 167, 370, 31);
    histWarn.setBounds (995, 208, 370, 31);
    alignAll.setBounds (995, 423, 380, 31);
    alignGroups.setBounds (995, 464, 380, 31);
    speedEdit.setBounds (1139, 520, 123, 30);
    warnDel.setBounds (995, 741, 380, 31);
    patchWarn.setBounds (995, 782, 380, 31);
    logging.setBounds (995, 825, 380, 31);
    logsBtn.setBounds (995, 867, 93, 27);
    diagBtn.setBounds (1104, 867, 116, 27);

    for (int i = 0; i < 16; ++i)
    {
        const int y = 122 + juce::roundToInt (i * 47.4f);
        keyNum[i]->setBounds (1407, y, 40, 30);
        keyTrig[i]->setBounds (1460, y, 81, 30);
        keyAction[i]->setBounds (1552, y, 328, 30);
    }
    importBtn.setBounds (1549, 893, 92, 28);
    exportBtn.setBounds (1670, 893, 92, 28);
    clearKeysBtn.setBounds (1788, 893, 92, 28);
}

} // namespace mav
