// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "MainComponent.h"
#include "Remote/PluginMirror.h"
#include "../Engine/Vst3QuickList.h"
#include "Profiles/AutoRouter.h"
#include "Engine/LiveTools.h"
#include "Engine/BandAuto.h"
#include "Show/SuperRackImport.h"
#include "Common/Updater.h"
#include "PluginThumbs.h"
#include "RackCopy.h"
#include "Remote/PhoneRemoteWindow.h"
#include <juce_dsp/juce_dsp.h>

namespace mav
{

//==============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    /** background = aberta pelo controle remoto: fica escondida no PC (atrás de tudo no Windows, fora da tela no Mac),
        sem barra de tarefas. O aparelho recebe a imagem dela e manda os toques. */
    PluginWindow (juce::AudioProcessor& processor, const juce::String& title, std::function<void()> closed, bool background = false)
        : DocumentWindow (title, Colours::panel, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
          onClosed (std::move (closed)), hidden (background)
    {
        if (hidden) addToDesktop (getDesktopWindowStyleFlags());   // de novo, sem a barra de tarefas
        setUsingNativeTitleBar (true);
        juce::AudioProcessorEditor* editor = processor.hasEditor() ? processor.createEditorIfNeeded() : nullptr;
        if (editor == nullptr)
            editor = new juce::GenericAudioProcessorEditor (processor);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        setAlwaysOnTop (! hidden);
        centreWithSize (getWidth(), getHeight());
       #if JUCE_MAC
        if (hidden)
        {
            const auto all = juce::Desktop::getInstance().getDisplays().getTotalBounds (true);
            setTopLeftPosition (all.getRight() + 400, all.getY() + 40);
        }
       #endif
        setVisible (true);
       #if JUCE_WINDOWS
        if (hidden)
            if (auto* peer = getPeer()) mavWindowToBack (peer->getNativeHandle());
       #endif
    }

    bool isHiddenForRemote() const { return hidden; }

    /** O usuário abriu este plugin no PC: a janela escondida aparece normal. */
    void showForUser()
    {
        if (! hidden) { toFront (true); return; }
        hidden = false;
        addToDesktop (getDesktopWindowStyleFlags());
        setAlwaysOnTop (true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }

    int getDesktopWindowStyleFlags() const override
    {
        auto f = DocumentWindow::getDesktopWindowStyleFlags();
        return hidden ? (f & ~juce::ComponentPeer::windowAppearsOnTaskbar) : f;
    }

    void closeButtonPressed() override
    {
        juce::MessageManager::callAsync ([cb = onClosed] { cb(); }); // destruída pelo dono, fora deste callback
    }

private:
    std::function<void()> onClosed;
    bool hidden = false;
};

//==============================================================================
EmbeddedEditor::EmbeddedEditor()
{
    setOpaque (true);
    viewport.setScrollBarsShown (true, true, false, false);
    viewport.setScrollBarThickness (12);
    viewport.setViewedComponent (&holder, false);
    addAndMakeVisible (viewport);
}

void EmbeddedEditor::show (juce::AudioProcessor& p)
{
    clear();
    processor = &p;
    juce::AudioProcessorEditor* ed = p.hasEditor() ? p.createEditorIfNeeded() : nullptr;
    if (ed == nullptr)
    {
        auto* generic = new juce::GenericAudioProcessorEditor (p);
        generic->setSize (juce::jmin (900, generic->getWidth()), juce::jmin (700, generic->getHeight()));
        ed = generic;
    }
    editor.reset (ed);
    naturalW = juce::jmax (1, ed->getWidth());
    naturalH = juce::jmax (1, ed->getHeight());
    holder.addAndMakeVisible (ed);
    ed->addComponentListener (this);
    layout();
}

void EmbeddedEditor::clear()
{
    if (editor != nullptr)
    {
        editor->removeComponentListener (this);
        holder.removeChildComponent (editor.get());
        editor.reset();   // o processor é avisado (editorBeingDeleted)
    }
    processor = nullptr;
    naturalW = naturalH = 0;
}

void EmbeddedEditor::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    if (! wasResized || inLayout || editor == nullptr) return;
    // o próprio plugin mudou de tamanho (ex.: botão de tamanho dentro do plugin)
    naturalW = editor->getWidth();
    naturalH = editor->getHeight();
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<EmbeddedEditor> (this)] { if (safe) safe->layout(); });
}

void EmbeddedEditor::layout()
{
    viewport.setBounds (getLocalBounds());
    if (editor == nullptr || inLayout) return;
    const auto area = getLocalBounds();
    if (area.getWidth() < 20 || area.getHeight() < 20) return;
    const juce::ScopedValueSetter<bool> guard (inLayout, true);

    // plugin redimensionável: encolhe (mantendo a proporção) até caber; nunca aumenta além do que ele quer
    if (editor->isResizable())
    {
        const float fit = juce::jmin (1.0f, (float) area.getWidth() / (float) naturalW, (float) area.getHeight() / (float) naturalH);
        const juce::Rectangle<int> want (editor->getX(), editor->getY(), juce::roundToInt (naturalW * fit), juce::roundToInt (naturalH * fit));
        if (want.getWidth() != editor->getWidth() || want.getHeight() != editor->getHeight())
        {
            if (auto* c = editor->getConstrainer())
                c->setBoundsForComponent (editor.get(), want, false, false, false, false);
            else
                editor->setSize (want.getWidth(), want.getHeight());
        }
    }

    // centralizado; se ainda for maior que a área (tamanho mínimo do plugin), rola
    const int ew = editor->getWidth(), eh = editor->getHeight();
    const bool needH = ew > area.getWidth(), needV = eh > area.getHeight();
    const int vw = area.getWidth() - (needV ? viewport.getScrollBarThickness() : 0);
    const int vh = area.getHeight() - (needH ? viewport.getScrollBarThickness() : 0);
    holder.setSize (juce::jmax (vw, ew), juce::jmax (vh, eh));
    editor->setTopLeftPosition ((holder.getWidth() - ew) / 2, (holder.getHeight() - eh) / 2);
}

static int windowKey (int rack, int slot) { return rack * slotsPerRack + slot; }

//==============================================================================
MainComponent::MainComponent (RackEngine& e, Show& s, juce::ApplicationProperties& p, ProfileLibrary& pr)
    : UIHost (e, s, p, pr),
      topBar (*this), sidePanel (*this),
      overview1 (*this, false), overview2 (*this, true),
      rackPage (*this), showPage (*this), patchPage (*this), setupPage (*this)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    tooltipWindow.setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf2181a1e));
    tooltipWindow.setColour (juce::TooltipWindow::textColourId, juce::Colour (0xffd8d8dc));
    tooltipWindow.setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xff48484d));

    auto* settings = props.getUserSettings();
    UIHost::settings.load (*settings);
    appLogger = juce::Logger::getCurrentLogger();
    if (auto xml = settings->getXmlValue ("pluginList"))
        engine.getKnownPlugins().recreateFromXml (*xml);
    engine.getKnownPlugins().addChangeListener (this);
    catalog = std::make_unique<PluginCatalog> (engine, *settings);
    engine.getDeviceManager().addChangeListener (this);
    show.addChangeListener (this);

    juce::StringArray midiIds;
    midiIds.addLines (settings->getValue ("midiInputs"));
    midiIds.removeEmptyStrings();
    engine.setMidiInputsEnabled (midiIds);
    engine.onMidi = [this] (const juce::MidiMessage& m) { handleMidi (m); };
    engine.onSlotWillChange = [this] (int r, int sl)
    {
        closePluginWindow (r, sl);
        if (r == embeddedRack && sl == embeddedSlot) { embedded.clear(); embeddedRack = embeddedSlot = -1; }
    };

    show.getOpenWindows = [this]
    {
        juce::StringArray w;
        for (auto& [key, win] : pluginWindows)
            w.add (juce::String (key / slotsPerRack) + ":" + juce::String (key % slotsPerRack));
        return w;
    };
    show.setOpenWindows = [this] (const juce::StringArray& w)
    {
        closeAllPlugins();
        for (auto& s2 : w)
            openPlugin (s2.upToFirstOccurrenceOf (":", false, false).getIntValue(), s2.fromFirstOccurrenceOf (":", false, false).getIntValue());
    };

    addAndMakeVisible (canvas);
    canvas.addAndMakeVisible (topBar);
    canvas.addAndMakeVisible (sidePanel);
    for (auto* c : std::initializer_list<juce::Component*> { &overview1, &overview2, &rackPage, &showPage, &patchPage, &setupPage })
        canvas.addChildComponent (c);

    layoutCanvas (designH);

    selectedRack = juce::jlimit (0, maxRacks - 1, settings->getIntValue ("selectedRack", 0));
    goToPage ((Page) juce::jlimit (0, (int) Page::NumPages - 1, settings->getIntValue ("page", 0)));

    setSize (juce::jmin (1600, settings->getIntValue ("windowW", 1600)), juce::jmin (900, settings->getIntValue ("windowH", 875)));
    applySettings();

    // Controle pelo celular: volta ligado se estava ligado (o mesmo QR code continua valendo)
    phoneRemote = std::make_unique<PhoneRemote> (*this);
    if (settings->getValue ("remoteToken").length() >= 8) phoneRemote->setToken (settings->getValue ("remoteToken"));
    else settings->setValue ("remoteToken", phoneRemote->getToken());
    if (settings->getBoolValue ("remoteOn", false) && ! juce::JUCEApplication::getCommandLineParameters().contains ("--autotest"))
        phoneRemote->start();

    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    engine.onMidi = nullptr;
    engine.onSlotWillChange = nullptr;
    show.getOpenWindows = nullptr;
    show.setOpenWindows = nullptr;
    embedded.clear();
    if (embedded.isOnDesktop()) embedded.removeFromDesktop();
    pluginWindows.clear();
    pluginManagerWindow.reset();
    phoneRemoteWindow.reset();
    phoneRemote.reset();   // para o servidor antes das páginas sumirem
    show.removeChangeListener (this);
    engine.getKnownPlugins().removeChangeListener (this);
    engine.getDeviceManager().removeChangeListener (this);
}

void MainComponent::loadStartupShow()
{
    const juce::File last (props.getUserSettings()->getValue ("lastShow"));
    const auto autosave = Show::autosaveFolder().getChildFile ("atual.mavshow");
    // O autosave é sempre o estado mais recente (inclusive mudanças não salvas no arquivo do show)
    auto f = (autosave.existsAsFile() && UIHost::settings.lastState) ? autosave : last;
    if (UIHost::settings.startup == 1) f = juce::File();   // STARTUP: EMPTY SESSION
    if (f.existsAsFile())
    {
        show.loadFrom (f);
        if (last.existsAsFile()) { show.showFile = last; show.showName = last.getFileNameWithoutExtension(); }
        juce::Logger::writeToLog ("Show carregado: " + f.getFullPathName()
                                  + (show.lastError.isNotEmpty() ? " | " + show.lastError : juce::String()));
    }
    selectedSnapshot = show.current;
    refreshAll();

    // procura versão nova alguns segundos depois de abrir (só avisa; nunca atualiza sozinho)
    juce::Component::SafePointer<MainComponent> safe (this);
    juce::Timer::callAfterDelay (8000, [safe] { if (safe != nullptr) safe->checkForUpdates (false); });
}

void MainComponent::saveSettings()
{
    auto* s = props.getUserSettings();
    if (auto xml = engine.getDeviceManager().createStateXml())
        s->setValue ("audioDevice", xml.get());
    if (auto xml = engine.getKnownPlugins().createXml())
        s->setValue ("pluginList", xml.get());
    s->setValue ("page", (int) page);
    s->setValue ("selectedRack", selectedRack);
    if (auto* w = getTopLevelComponent()) { s->setValue ("windowW", w->getWidth()); s->setValue ("windowH", w->getHeight()); }
    if (show.showFile != juce::File()) s->setValue ("lastShow", show.showFile.getFullPathName());

    if (show.autosaveEnabled)
    {
        auto folder = Show::autosaveFolder();
        folder.createDirectory();
        show.saveTo (folder.getChildFile ("atual.mavshow"));
    }
    props.saveIfNeeded();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);
}

void MainComponent::layoutCanvas (int h)
{
    // a tela é desenhada em 1920 de largura; a altura cresce em telas mais altas (ex.: Mac 16:10)
    canvasH = h;
    const int ph = h - 105;
    topBar.setBounds (0, 0, designW, 95);
    sidePanel.setBounds (1700, 100, 216, ph);
    overview1.setBounds (4, 100, 1691, ph);
    overview2.setBounds (4, 100, 1691, ph);
    rackPage.setBounds (4, 100, 1691, ph);
    showPage.setBounds (4, 100, 1912, ph);
    patchPage.setBounds (4, 100, 1912, ph);
    setupPage.setBounds (4, 100, 1912, ph);
    canvas.setSize (designW, h);
}

void MainComponent::resized()
{
    // Escala proporcional (sem distorcer). Base: 1920x1050 (16:9).
    // Janela proporcionalmente mais alta (16:10, 4:3...): escala pela largura e a interface ganha altura,
    // em vez de sobrar faixa preta em cima e embaixo. Mais larga que 16:9: fica igual a antes (centraliza).
    const float sx = (float) getWidth() / designW, sy = (float) getHeight() / designH;
    float s = UIHost::settings.autoScaling ? juce::jmin (sx, sy) : juce::jmin (1.0f, sx, sy);
    int h = designH;
    if (sy > sx && getWidth() > 0)
    {
        s = UIHost::settings.autoScaling ? sx : juce::jmin (1.0f, sx);
        h = juce::jlimit (designH, maxDesignH, (int) std::floor ((float) getHeight() / s));
    }
    if (forcedCanvasH > 0) h = forcedCanvasH;   // autoteste: --altura=<H> simula outra proporção de tela
    if (h != canvasH) layoutCanvas (h);
    // Janela um pouco mais larga que 16:9 (ex.: notebook 1366x768 com barra de título): estica até 12% na
    // largura em vez de deixar faixas pretas dos lados (a diferença é imperceptível). Mais larga que isso, centraliza.
    float sxUsed = s;
    if (UIHost::settings.autoScaling && sx > s)
        sxUsed = juce::jmin (sx, s * 1.12f);
    const float ox = ((float) getWidth() - designW * sxUsed) * 0.5f;
    const float oy = juce::jmax (0.0f, ((float) getHeight() - (float) h * s) * 0.5f);
    canvas.setTransform (juce::AffineTransform::scale (sxUsed, s).translated (ox, oy));
    updateEmbeddedEditor();
}

void MainComponent::updateEmbeddedEditor()
{
    juce::AudioProcessor* want = nullptr;
    if (page == Page::Rack && juce::isPositiveAndBelow (selectedSlot, slotsPerRack) && ! isPluginOpen (selectedRack, selectedSlot))
        if (auto* s = engine.getSlot (selectedRack, selectedSlot); s != nullptr && s->instance != nullptr)
            want = s->instance.get();

    if (want != embedded.processor || selectedRack != embeddedRack || selectedSlot != embeddedSlot)
    {
        embedded.clear();
        embeddedRack = embeddedSlot = -1;
        if (want != nullptr)
        {
            embedded.show (*want);
            embeddedRack = selectedRack;
            embeddedSlot = selectedSlot;
            // miniatura do slot: foto do plugin depois que ele termina de desenhar (só se ainda não existe)
            if (auto* s = engine.getSlot (selectedRack, selectedSlot); s != nullptr && ! PluginThumbs::get().has (s->description))
                juce::Timer::callAfterDelay (2500, [safe = juce::Component::SafePointer<MainComponent> (this), want, r = selectedRack, sl = selectedSlot]
                                                   { if (safe != nullptr) safe->captureThumb (want, r, sl); });
        }
    }
    // janela nativa filha da janela principal (corta o plugin na borda da área)
    auto* top = getTopLevelComponent();
    auto* peer = top != nullptr ? top->getPeer() : nullptr;
    if (want != nullptr && peer != nullptr)
    {
        if (! embedded.isOnDesktop())
            embedded.addToDesktop (0, peer->getNativeHandle());
        embedded.setBounds (top->getLocalArea (&rackPage, rackPage.getEditorBounds()).reduced (1));
    }
    embedded.setVisible (want != nullptr && peer != nullptr);
}

void MainComponent::captureThumb (juce::AudioProcessor* proc, int rack, int slot)
{
    // só fotografa o plugin que continua na tela, inteiro, sem menu ou janela por cima
    auto* s = engine.getSlot (rack, slot);
    auto* ed = embedded.getEditor();
    if (s == nullptr || ed == nullptr || embedded.processor != proc || embeddedRack != rack || embeddedSlot != slot) return;
    if (PluginThumbs::get().has (s->description)) return;
    const char* why = ! embedded.isShowing() ? "fora da tela"
                    : ! juce::Process::isForegroundProcess() ? "app em segundo plano"
                    : juce::Component::getCurrentlyModalComponent() != nullptr ? "janela por cima" : nullptr;
    // plugin maior que a área (com rolagem): fotografa só a parte que aparece, sem as barras de rolagem
    juce::Rectangle<int> visible;
    if (! embedded.fitsWithoutScroll())
    {
        visible = embedded.getScreenBounds();
        const int bar = juce::LookAndFeel::getDefaultLookAndFeel().getDefaultScrollbarWidth() + 2;
        if (ed->getWidth() > embedded.getWidth())   visible.removeFromBottom (bar);
        if (ed->getHeight() > embedded.getHeight()) visible.removeFromRight (bar);
    }
    if (why == nullptr && PluginThumbs::get().capture (*ed, s->description, visible))
        rackPage.repaint();
    else
        juce::Logger::writeToLog ("Miniatura de " + s->description.name + " ficou para depois: " + juce::String (why != nullptr ? why : "imagem vazia"));
}

void MainComponent::goToPage (Page p)
{
    if (locked && UIHost::settings.lockUnattended && ! selfTesting && p != page) return;   // LOCK UNATTENDED: tela presa
    page = p;
    overview1.setVisible (p == Page::Overview1);
    overview2.setVisible (p == Page::Overview2);
    rackPage.setVisible (p == Page::Rack);
    showPage.setVisible (p == Page::Show);
    patchPage.setVisible (p == Page::Patch);
    setupPage.setVisible (p == Page::Setup);
    sidePanel.setVisible (p == Page::Overview1 || p == Page::Overview2 || p == Page::Rack);
    refreshAll();
}

void MainComponent::refreshAll()
{
    topBar.refresh();
    if (sidePanel.isVisible()) sidePanel.refresh();
    switch (page)
    {
        case Page::Overview1: overview1.refresh(); break;
        case Page::Overview2: overview2.refresh(); break;
        case Page::Rack:      rackPage.refresh(); break;
        case Page::Show:      showPage.refresh(); break;
        case Page::Patch:     patchPage.refresh(); break;
        case Page::Setup:     setupPage.refresh(); break;
        case Page::NumPages:  break;
    }
    updateEmbeddedEditor();
}

void MainComponent::selectRack (int rack)
{
    selectedRack = juce::jlimit (0, rackCount() - 1, rack);
    // só a overview que está na tela acompanha o rack (cada uma guarda a sua camada)
    if (page == Page::Overview2) overview2.showRack (selectedRack);
    else overview1.showRack (selectedRack);
    refreshAll();
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &engine.getKnownPlugins())
    {
        if (auto xml = engine.getKnownPlugins().createXml())
            props.getUserSettings()->setValue ("pluginList", xml.get());
        return;
    }
    if (source == &engine.getDeviceManager())
    {
        if (auto xml = engine.getDeviceManager().createStateXml())
            props.getUserSettings()->setValue ("audioDevice", xml.get());
    }
    refreshAll();
}

void MainComponent::timerCallback()
{
    ++ticks;
    switch (page)
    {
        case Page::Overview1: overview1.tick(); break;
        case Page::Overview2: overview2.tick(); break;
        case Page::Rack:      rackPage.tick(); break;
        default: break;
    }
    if (ticks % 6 == 0)
        topBar.tick();
    {   // BANDA AUTO: um APRENDER terminou (a thread de análise conta) -> o show tem referência nova
        static int learnSeen = 0;
        if (engine.bandLearnDone.load() != learnSeen) { learnSeen = engine.bandLearnDone.load(); show.markDirty(); }
    }
    if (ticks % 60 == 0 && engine.getDeviceManager().getCurrentAudioDevice() == nullptr)
        if (engine.tryReopenDevice())
            refreshAll();
}

//==============================================================================
void MainComponent::openPlugin (int rack, int slot)
{
    auto* s = engine.getSlot (rack, slot);
    if (s == nullptr || s->instance == nullptr)
        return;

    const int key = windowKey (rack, slot);
    if (auto it = pluginWindows.find (key); it != pluginWindows.end())
    {
        remoteOpened.erase (key);   // estava escondida para o controle remoto: agora é do usuário
        it->second->showForUser();
        return;
    }

    if (embedded.processor == s->instance.get()) { embedded.clear(); embeddedRack = embeddedSlot = -1; } // o editor vai para a janela

    const auto title = juce::String (rack + 1) + " " + engine.getRack (rack).name + "  -  " + juce::String (slot + 1) + ": " + s->getName();
    pluginWindows[key] = std::make_unique<PluginWindow> (*s->instance, title, [this, rack, slot] { closePluginWindow (rack, slot); refreshAll(); });
    selectedSlot = slot;
    refreshAll();
}

void MainComponent::closePluginWindow (int rack, int slot)
{
    pluginWindows.erase (windowKey (rack, slot));
    remoteOpened.erase (windowKey (rack, slot));
}

juce::Component* MainComponent::remotePluginEditor (int rack, int slot, bool open)
{
    auto* s = engine.getSlot (rack, slot);
    if (s == nullptr || s->instance == nullptr) return nullptr;
    const int key = windowKey (rack, slot);
    auto it = pluginWindows.find (key);
    if (it == pluginWindows.end())
    {
        // embutido na página RACK e visível: usa esse mesmo
        if (embedded.processor == s->instance.get() && embedded.getEditor() != nullptr && embedded.getEditor()->isShowing())
            return embedded.getEditor();
        if (! open) return nullptr;
        if (embedded.processor == s->instance.get()) { embedded.clear(); embeddedRack = embeddedSlot = -1; }
        const auto title = juce::String (rack + 1) + " " + engine.getRack (rack).name + "  -  " + juce::String (slot + 1) + ": " + s->getName();
        it = pluginWindows.emplace (key, std::make_unique<PluginWindow> (*s->instance, title,
                                     [this, rack, slot] { closePluginWindow (rack, slot); refreshAll(); }, true)).first;
        remoteOpened.insert (key);
        juce::Logger::writeToLog ("Controle remoto: abriu o plugin " + s->getName() + " (rack " + juce::String (rack + 1) + ", slot " + juce::String (slot + 1) + ")");
    }
    auto& w = *it->second;
    if (w.isMinimised()) w.setMinimised (false);
    return w.getContentComponent();
}

void MainComponent::remotePluginClose (int rack, int slot)
{
    if (remoteOpened.count (windowKey (rack, slot)) == 0) return;
    closePluginWindow (rack, slot);
    refreshAll();
}

void MainComponent::showPlugin (int rack, int slot)
{
    if (engine.getSlot (rack, slot) == nullptr) return;
    if (auto it = pluginWindows.find (windowKey (rack, slot)); it != pluginWindows.end())
    {
        it->second->toFront (true);   // já está solto: traz para frente
        return;
    }
    selectedSlot = slot;
    if (selectedRack != rack) selectRack (rack);
    if (page != Page::Rack) goToPage (Page::Rack);
    else refreshAll();
}

void MainComponent::togglePlugin (int rack, int slot)
{
    if (isPluginOpen (rack, slot)) { closePluginWindow (rack, slot); refreshAll(); }
    else openPlugin (rack, slot);
}

bool MainComponent::isPluginOpen (int rack, int slot) const
{
    return pluginWindows.count (windowKey (rack, slot)) > 0;
}

void MainComponent::closeAllPlugins()
{
    pluginWindows.clear();
    remoteOpened.clear();
    embedded.clear();
    embeddedRack = embeddedSlot = -1;
    refreshAll();
}

void MainComponent::showPluginManager()
{
    if (pluginManagerWindow == nullptr)
    {
        struct Win : public juce::DocumentWindow
        {
            Win (RackEngine& e, juce::PropertiesFile* settings)
                : DocumentWindow ("Plugins", Colours::panel, DocumentWindow::closeButton)
            {
                const auto deadMansPedal = settings->getFile().getSiblingFile ("PluginScanCrash.txt");
                auto* list = new juce::PluginListComponent (e.getFormatManager(), e.getKnownPlugins(), deadMansPedal, settings, true);
                list->setOptionsButtonText ("Opções / Escanear..."_t);
                setContentOwned (list, false);
                setUsingNativeTitleBar (true);
                setResizable (true, false);
                centreWithSize (820, 600);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        pluginManagerWindow = std::make_unique<Win> (engine, props.getUserSettings());
    }
    pluginManagerWindow->setVisible (true);
    pluginManagerWindow->toFront (true);
}

void MainComponent::showPhoneRemote()
{
    if (phoneRemoteWindow == nullptr)
    {
        struct Win : public juce::DocumentWindow
        {
            Win (PhoneRemote& r, juce::PropertiesFile& p)
                : DocumentWindow ("Controle pelo celular / tablet"_t, Colours::panel, DocumentWindow::closeButton)
            {
                auto* panel = new PhoneRemotePanel (r, p);
                r.onStateChanged = [sp = juce::Component::SafePointer<PhoneRemotePanel> (panel)]
                {
                    juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->refresh(); });
                };
                setContentOwned (panel, false);
                setUsingNativeTitleBar (true);
                setResizable (false, false);
                centreWithSize (580, 760);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        phoneRemoteWindow = std::make_unique<Win> (*phoneRemote, *props.getUserSettings());
    }
    phoneRemoteWindow->setVisible (true);
    phoneRemoteWindow->toFront (true);
}

void MainComponent::insertFromMenu (int rack, int slot, const juce::PluginDescription& desc)
{
    juce::MouseCursor::showWaitCursor();
    catalog->beginRisky (desc.fileOrIdentifier);
    const auto err = engine.loadPlugin (rack, slot, desc);
    catalog->endRisky();
    juce::MouseCursor::hideWaitCursor();
    if (err.isNotEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, desc.name, err);
        return;
    }
    auto& r = engine.getRack (rack);
    r.used = true;
    selectedRack = rack;
    selectedSlot = slot;
    show.touch();
    showPlugin (rack, slot);   // abre embutido na página RACK (para soltar: ícone no canto)
}

void MainComponent::insertFromCatalog (int rack, int slot, int index)
{
    const auto& entries = catalog->getEntries();
    if (! juce::isPositiveAndBelow (index, (int) entries.size())) return;
    const auto entry = entries[(size_t) index];

    if (entry.crashedBefore && ! selfTesting)
    {
        // já travou antes: pergunta antes de gastar tempo tentando de novo
        juce::Component::SafePointer<MainComponent> safe (this);
        const juce::String nl2 = juce::String::charToString (10) + juce::String::charToString (10);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, entry.name,
            "Este plugin travou ao ser aberto e está bloqueado."_t + nl2
            + "Provável causa: instalação antiga ou fora da pasta certa. Reinstale/atualize pelo instalador do fabricante."_t + nl2
            + "Tentar abrir mesmo assim? (é seguro: se travar de novo, o Mix Ao Vivo continua aberto, mas pode levar até 1 minuto)"_t,
            "TENTAR", "CANCELAR", nullptr,
            juce::ModalCallbackFunction::create ([safe, rack, slot, index] (int r)
            {
                if (r == 1 && safe != nullptr) safe->openCatalogEntry (rack, slot, index);
            }));
        return;
    }
    openCatalogEntry (rack, slot, index);
}

void MainComponent::openCatalogEntry (int rack, int slot, int index)
{
    const auto& entries = catalog->getEntries();
    if (! juce::isPositiveAndBelow (index, (int) entries.size())) return;
    const auto entry = entries[(size_t) index];

    juce::String error;
    juce::MouseCursor::showWaitCursor();
    const auto types = catalog->resolve (entry, error);
    juce::MouseCursor::hideWaitCursor();

    if (types.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, entry.name, error);
        return;
    }
    if (types.size() == 1)
    {
        insertFromMenu (rack, slot, types[0]);
        return;
    }

    // Arquivo com vários plugins (ex.: shells): escolhe qual
    menuTypes = types;
    juce::PopupMenu m;
    juce::KnownPluginList::addToMenu (m, menuTypes, juce::KnownPluginList::sortAlphabetically);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, rack, slot] (int r)
    {
        const int i = juce::KnownPluginList::getIndexChosenByMenu (menuTypes, r);
        if (juce::isPositiveAndBelow (i, menuTypes.size()))
            insertFromMenu (rack, slot, menuTypes[i]);
    });
}

void MainComponent::pluginMenu (int rack, int slot, juce::Component* anchor)
{
    auto* s = engine.getSlot (rack, slot);
    const auto& entries = catalog->getEntries();
    juce::PopupMenu m, list, hot, move;

    // Todos os plugins instalados, por fabricante ou por função (nada é aberto até você escolher)
    const bool byFunction = props.getUserSettings()->getValue ("pluginGroupBy") == "funcao";
    {
        auto label = [&] (const PluginCatalog::Entry& e, bool withVendor)
        {
            return (e.crashedBefore ? juce::String::fromUTF8 ("\xe2\x9a\xa0 ") : juce::String()) + e.name
                   + (e.formatName != "VST3" ? juce::String ("  (AU)") : juce::String())
                   + (withVendor && e.vendor != "Outros" ? "   -  " + e.vendor : juce::String());
        };
        auto ticked = [&] (const PluginCatalog::Entry& e) { return s != nullptr && s->description.fileOrIdentifier == e.identifier; };

        if (byFunction)
        {
            for (auto& cat : PluginCatalog::categoryOrder())
            {
                std::vector<int> idx;
                for (int i = 0; i < (int) entries.size(); ++i)
                    if (entries[(size_t) i].category == cat) idx.push_back (i);
                if (idx.empty()) continue;
                std::sort (idx.begin(), idx.end(), [&] (int a, int b)
                           { return entries[(size_t) a].name.compareIgnoreCase (entries[(size_t) b].name) < 0; });
                juce::PopupMenu sub;
                for (int i : idx) sub.addItem (50000 + i, label (entries[(size_t) i], true), true, ticked (entries[(size_t) i]));
                list.addSubMenu (cat + "  (" + juce::String ((int) idx.size()) + ")", sub);
            }
        }
        else
        {
            juce::PopupMenu vendorMenu;
            juce::String vendor;
            for (int i = 0; i < (int) entries.size(); ++i)
            {
                const auto& e = entries[(size_t) i];
                if (e.vendor != vendor && vendorMenu.getNumItems() > 0)
                {
                    list.addSubMenu (vendor, vendorMenu);
                    vendorMenu = juce::PopupMenu();
                }
                vendor = e.vendor;
                vendorMenu.addItem (50000 + i, label (e, false), true, ticked (e));
            }
            if (vendorMenu.getNumItems() > 0) list.addSubMenu (vendor, vendorMenu);
        }
    }

    m.addSectionHeader (engine.getRack (rack).name + "  -  slot " + juce::String (slot + 1));
    if (s != nullptr)
    {
        m.addItem (1, isPluginOpen (rack, slot) ? "Fechar janela" : "Abrir janela");
        m.addItem (2, "Bypass", true, s->bypassed.load());
        for (int h = 0; h < 12; ++h)
        {
            const auto& hp = show.hotPlugins[(size_t) h];
            hot.addItem (100 + h, "Hot Plugin " + juce::String (h + 1)
                                  + (hp.isSet() && engine.getSlot (hp.rack, hp.slot) ? "  (" + engine.getSlot (hp.rack, hp.slot)->getName() + ")" : juce::String()),
                         true, hp.rack == rack && hp.slot == slot);
        }
        m.addSubMenu ("Atribuir a Hot Plugin", hot);
        for (int t = 0; t < slotsPerRack; ++t)
            if (t != slot) move.addItem (200 + t, "Slot " + juce::String (t + 1));
        m.addSubMenu ("Mover para", move);
        m.addItem (8, "Copiar plugin (com os ajustes)");
        if (show.hasPluginClipboard())
            m.addItem (9, "Colar plugin copiado: " + show.pluginClipboardName() + " (troca este)");
        m.addSeparator();
        m.addSubMenu ("Substituir por", list, list.getNumItems() > 0);
        m.addItem (3, "Remover plugin");
    }
    else
    {
        if (show.hasPluginClipboard())
        {
            m.addItem (9, "Colar plugin copiado: " + show.pluginClipboardName());
            m.addSeparator();
        }
        if (list.getNumItems() == 0)
            m.addItem (-1, "Nenhum plugin encontrado nas pastas", false);
        else
            for (juce::PopupMenu::MenuItemIterator it (list); it.next();)
                m.addItem (it.getItem());
    }
    m.addSeparator();
    {
        juce::PopupMenu groupBy;
        groupBy.addItem (6, "Fabricante", true, ! byFunction);
        groupBy.addItem (7, "Função (EQ, Compressor, Reverb...)"_t, true, byFunction);
        m.addSubMenu ("Agrupar por: "_t + (byFunction ? "Função"_t : juce::String ("Fabricante")), groupBy);
    }
    m.addItem (5, "Atualizar lista de plugins");
    m.addItem (4, "Escaneamento completo (lento)...");

    juce::Component::SafePointer<juce::Component> safeAnchor (anchor);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, rack, slot, safeAnchor] (int r)
    {
        if (r == 0) return;
        if (r == 6 || r == 7)
        {
            props.getUserSettings()->setValue ("pluginGroupBy", r == 7 ? "funcao" : "fabricante");
            props.getUserSettings()->saveIfNeeded();
            if (safeAnchor != nullptr) pluginMenu (rack, slot, safeAnchor.getComponent());   // reabre já no novo jeito
            return;
        }
        if (r == 1) { togglePlugin (rack, slot); return; }
        if (r == 2) { if (auto* sl = engine.getSlot (rack, slot)) show.setBypass (rack, slot, ! sl->bypassed.load()); return; }
        if (r == 3) { engine.removePlugin (rack, slot); show.touch(); return; }
        if (r == 8) { show.copyPluginToClipboard (rack, slot); return; }
        if (r == 9) { show.pastePlugin (rack, slot); refreshAll(); return; }
        if (r == 4) { showPluginManager(); return; }
        if (r == 5) { catalog->refresh(); refreshAll(); return; }
        if (r >= 100 && r < 112) { show.hotPlugins[(size_t) (r - 100)] = { rack, slot }; show.markDirty(); return; }
        if (r >= 200 && r < 200 + slotsPerRack) { engine.movePlugin (rack, slot, r - 200); show.touch(); return; }
        if (r >= 50000) insertFromCatalog (rack, slot, r - 50000);
    });
}

void MainComponent::rackMenu (int rack, juce::Component* anchor)
{
    auto& r = engine.getRack (rack);
    juce::PopupMenu m, colours, lat, link;
    m.addSectionHeader (juce::String (rack + 1) + "  " + r.name);
    m.addItem (1, "Abrir na página RACK"_t);
    m.addItem (2, "Renomear...");
    for (int i = 0; i < 12; ++i) colours.addColouredItem (100 + i, "Cor " + juce::String (i + 1), rackPalette (i), true, r.colour == rackPalette (i));
    m.addSubMenu ("Cor", colours);
    lat.addItem (200, "Nenhum", true, r.latencyGroup == 0);
    link.addItem (300, "Nenhum", true, r.linkGroup == 0);
    for (int g = 1; g <= 16; ++g)
    {
        lat.addItem (200 + g, "Latency Group " + juce::String (g), true, r.latencyGroup == g);
        link.addItem (300 + g, "Link Group " + juce::String (g), true, r.linkGroup == g);
    }
    m.addSubMenu ("Latency Group", lat);
    m.addSubMenu ("Link Group", link);
    m.addItem (3, r.on.load() ? "Rack OFF (bypass de todos os plugins)" : "Rack ON");
    m.addItem (4, r.mute.load() ? "Tirar mute" : "Mute");
    m.addSeparator();
    RackCopy::addMenuItems (m, *this, 900);
    m.addSeparator();
    m.addItem (5, "Limpar rack");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, rack] (int res)
    {
        auto& R = engine.getRack (rack);
        if (RackCopy::handleMenuResult (*this, rack, res, 900)) return;
        if (res == 1) { selectRack (rack); goToPage (Page::Rack); }
        else if (res == 2) askText ("Rack " + juce::String (rack + 1), "Nome do rack:", R.name,
                                    [this, rack] (const juce::String& n) { if (n.isNotEmpty()) show.setRackName (rack, n); });
        else if (res == 3) show.setOn (rack, ! R.on.load());
        else if (res == 4) show.setMute (rack, ! R.mute.load());
        else if (res == 5) confirm ("Limpar rack", "Remover todos os plugins e a configuração do rack "_t + juce::String (rack + 1) + "?",
                                    [this, rack] { engine.clearRack (rack); engine.clearLiveTools (rack); show.touch(); });
        else if (res >= 100 && res < 112) show.setRackColour (rack, rackPalette (res - 100));
        else if (res >= 200 && res <= 216) { R.latencyGroup = res - 200; R.used = true; engine.updateDelays(); show.markDirty(); }
        else if (res >= 300 && res <= 316) { R.linkGroup = res - 300; R.used = true; show.markDirty(); }
    });
}

void MainComponent::ioMenu (int rack, bool input, bool b, juce::Component* anchor)
{
    const auto names = input ? engine.getInputNames() : engine.getOutputNames();
    auto& r = engine.getRack (rack);
    const auto cur = IOSel::decode ((input ? (b ? r.inB : r.inA) : (b ? r.outB : r.outA)).load());

    juce::PopupMenu m, mono, stereo;
    m.addSectionHeader ((input ? "ENTRADA " : "SAÍDA "_t) + juce::String (b ? "B" : "A") + "  -  " + r.name);
    m.addItem (1, "Nenhuma", true, ! cur.isValid());

    auto addGrouped = [&] (juce::PopupMenu& target, bool st)
    {
        const int step = st ? 2 : 1;
        const int count = names.size();
        juce::PopupMenu group;
        int groupStart = 0;
        for (int ch = 0; ch + (st ? 1 : 0) < count; ch += step)
        {
            const auto label = st ? juce::String (ch + 1) + "-" + juce::String (ch + 2) + "   " + names[ch] + " / " + names[ch + 1]
                                  : juce::String (ch + 1) + "   " + names[ch];
            const int id = 1000 + ch + (st ? 10000 : 0);
            const bool ticked = cur.channel == ch && cur.stereo == st;
            if (count <= 32) target.addItem (id, label, true, ticked);
            else
            {
                group.addItem (id, label, true, ticked);
                if ((ch - groupStart) / step == 15 || ch + step + (st ? 1 : 0) >= count)
                {
                    target.addSubMenu (juce::String (groupStart + 1) + " - " + juce::String (ch + step), group);
                    group = juce::PopupMenu();
                    groupStart = ch + step;
                }
            }
        }
    };
    addGrouped (mono, false);
    addGrouped (stereo, true);
    m.addSubMenu ("Mono", mono, names.size() > 0);
    m.addSubMenu ("Estéreo"_t, stereo, names.size() > 1);
    if (! input && b)
        m.addItem (2, "Saída B ligada"_t, true, r.outBOn.load());
    if (names.isEmpty())
        m.addItem (-1, "(nenhuma interface aberta - veja SETUP)", false);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, rack, input, b] (int res)
    {
        if (res == 0) return;
        if (res == 2) { auto& R = engine.getRack (rack); R.outBOn = ! R.outBOn.load(); show.markDirty(); return; }
        IOSel sel;
        if (res >= 1000)
        {
            const int v = res - 1000;
            sel.stereo = v >= 10000;
            sel.channel = v % 10000;
        }
        auto apply = [this, rack, input, b, sel]
        {
            if (input) show.setInput (rack, b, sel);
            else       show.setOutput (rack, b, sel);
            // A/B INPUTS & OUTPUTS: a saída acompanha a entrada
            if (input && UIHost::settings.alignOutputs && sel.isValid()
                && sel.channel + (sel.stereo ? 1 : 0) < engine.getOutputNames().size())
                show.setOutput (rack, b, sel);
            if (input && sel.isValid() && engine.getRack (rack).name == "Rack " + juce::String (rack + 1))
            {
                const auto names2 = engine.getInputNames();
                if (juce::isPositiveAndBelow (sel.channel, names2.size()) && ! sel.stereo)
                    engine.getRack (rack).name = names2[sel.channel];
            }
            refreshAll();
        };
        // SHOW PATCH WARNINGS: avisa se outro rack já usa o mesmo canal
        juce::String usedBy;
        if (UIHost::settings.patchWarnings && sel.isValid())
            for (int o = 0; o < maxRacks && usedBy.isEmpty(); ++o)
            {
                if (o == rack || ! engine.getRack (o).used.load()) continue;
                auto& R = engine.getRack (o);
                for (auto* a : { input ? &R.inA : &R.outA, input ? &R.inB : &R.outB })
                {
                    const auto other = IOSel::decode (a->load());
                    if (! other.isValid()) continue;
                    const int a0 = other.channel, a1 = other.channel + (other.stereo ? 1 : 0);
                    const int b0 = sel.channel, b1 = sel.channel + (sel.stereo ? 1 : 0);
                    if (a0 <= b1 && b0 <= a1) { usedBy = juce::String (o + 1) + " " + R.name; break; }
                }
            }
        if (usedBy.isNotEmpty())
            confirm ("PATCH", (input ? "Essa entrada" : "Essa saída"_t) + juce::String (" já é usada pelo rack "_t) + usedBy + ". Usar mesmo assim?"_t, apply);
        else
            apply();
    });
}

void MainComponent::autoRoute()
{
    AutoRouter::apply (show, patchPage.currentProfile(), true);
    refreshAll();
}

//==============================================================================
void MainComponent::fileMenu (juce::Component* anchor)
{
    juce::PopupMenu m, history;
    m.addSectionHeader ("SHOW: " + show.showName);
    m.addItem (1, "Novo show");
    m.addItem (2, "Abrir show...");
    m.addItem (3, "Salvar show", true);
    m.addItem (4, "Salvar show como...");
    auto files = show.getHistory();
    for (int i = 0; i < juce::jmin (30, files.size()); ++i)
        history.addItem (1000 + i, files[i].getFileNameWithoutExtension());
    m.addSubMenu ("Histórico"_t, history, ! files.isEmpty());
    m.addSeparator();
    m.addItem (9, "Auto-route: um rack por entrada da interface");
    m.addItem (5, "Plugins: escanear / gerenciar...");
    m.addItem (6, "Fechar todas as janelas de plugin");
    m.addItem (7, "Tela cheia", true, getPeer() != nullptr && getPeer()->isFullScreen());
    m.addSeparator();
    m.addItem (11, "Controle pelo celular / tablet..."_t, true, phoneRemote != nullptr && phoneRemote->isRunning());
    m.addItem (10, "Procurar atualizações (versão "_t + Updater::currentVersion() + ")...");
    m.addItem (8, "Sair");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, files] (int r)
    {
        if (r == 1) confirm ("Novo show", "Começar um show vazio? (o atual fica no histórico do autosave)"_t, [this] { closeAllPlugins(); show.newShow(); });
        else if (r == 2) openShow();
        else if (r == 3) { if (show.showFile == juce::File()) saveShowAs(); else show.saveTo (show.showFile); refreshAll(); }
        else if (r == 4) saveShowAs();
        else if (r == 5) showPluginManager();
        else if (r == 6) closeAllPlugins();
        else if (r == 7)
        {
            if (auto* w = dynamic_cast<juce::ResizableWindow*> (getTopLevelComponent()))
                w->setFullScreen (! w->isFullScreen());
        }
        else if (r == 8) juce::JUCEApplication::getInstance()->systemRequestedQuit();
        else if (r == 10) checkForUpdates (true);
        else if (r == 11) showPhoneRemote();
        else if (r == 9)
            confirm ("AUTO-ROUTE", "Criar um rack por entrada da interface (entrada N -> saída N)? Os plugins já carregados são mantidos."_t,
                     [this] { autoRoute(); });
        else if (r >= 1000 && r - 1000 < files.size())
        {
            const auto f = files[r - 1000];
            confirm ("Histórico"_t, "Voltar o show para " + f.getFileNameWithoutExtension() + "?", [this, f]
            {
                closeAllPlugins();
                show.loadFrom (f);
                selectedSnapshot = show.current;
                refreshAll();
            });
        }
    });
}

static juce::File showsFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    const auto path = base.getFullPathName().toLowerCase();
    if (path.contains ("onedrive") || path.contains ("dropbox") || path.contains ("icloud"))
        base = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    auto f = base.getChildFile ("Mix Ao Vivo").getChildFile ("Shows");
    f.createDirectory();
    return f;
}

juce::File MainComponent::getShowsFolder() { return showsFolder(); }

void MainComponent::saveShow()
{
    if (show.showFile == juce::File()) { saveShowAs(); return; }
    if (show.saveTo (show.showFile)) props.getUserSettings()->setValue ("lastShow", show.showFile.getFullPathName());
    refreshAll();
}

void MainComponent::loadShow (const juce::File& f)
{
    if (! f.existsAsFile()) return;
    confirm ("LOAD", "Abrir o show \"" + f.getFileNameWithoutExtension() + "\"? (o atual fica no histórico do autosave)"_t, [this, f]
    {
        closeAllPlugins();
        if (show.loadFrom (f)) props.getUserSettings()->setValue ("lastShow", f.getFullPathName());
        if (show.lastError.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "LOAD", show.lastError);
        selectedSnapshot = show.current;
        refreshAll();
    });
}

void MainComponent::newShowAsk()
{
    confirm ("NEW", "Começar um show novo, vazio? (o atual fica no histórico do autosave)"_t,
             [this] { closeAllPlugins(); show.newShow(); selectedSnapshot = -1; refreshAll(); });
}

void MainComponent::clearShowAsk()
{
    confirm ("CLEAR", "Limpar todos os racks, plugins e snapshots deste show? O nome e o arquivo continuam (o atual fica no histórico do autosave)."_t,
             [this]
             {
                 const auto file = show.showFile;
                 const auto name = show.showName;
                 const auto notes = show.showNotes;
                 closeAllPlugins();
                 show.newShow();
                 show.showFile = file; show.showName = name; show.showNotes = notes;
                 selectedSnapshot = -1;
                 show.markDirty();
                 refreshAll();
             });
}

void MainComponent::historyMenu (juce::Component* anchor)
{
    juce::PopupMenu m;
    auto files = show.getHistory();
    m.addSectionHeader ("HISTÓRICO"_t);
    for (int i = 0; i < juce::jmin (40, files.size()); ++i)
        m.addItem (1 + i, files[i].getFileNameWithoutExtension());
    if (files.isEmpty()) m.addItem (-1, "(vazio)", false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, files] (int r)
    {
        if (r < 1 || r > files.size()) return;
        const auto f = files[r - 1];
        auto restore = [this, f]
        {
            closeAllPlugins();
            show.loadFrom (f);
            selectedSnapshot = show.current;
            refreshAll();
        };
        if (UIHost::settings.historyWarnings)
            confirm ("HISTORY", "Voltar o show para " + f.getFileNameWithoutExtension() + "?", restore);
        else
            restore();
    });
}

void MainComponent::saveShowAs()
{
    chooser = std::make_unique<juce::FileChooser> ("Salvar show", showsFolder().getChildFile (show.showName + ".mavshow"), "*.mavshow");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            f = f.withFileExtension ("mavshow");
            if (show.saveTo (f)) props.getUserSettings()->setValue ("lastShow", f.getFullPathName());
            refreshAll();
        });
}

void MainComponent::openShow()
{
    chooser = std::make_unique<juce::FileChooser> ("Abrir show", showsFolder(), "*.mavshow");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            closeAllPlugins();
            if (show.loadFrom (f)) props.getUserSettings()->setValue ("lastShow", f.getFullPathName());
            if (show.lastError.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Abrir show", show.lastError);
            selectedSnapshot = show.current;
            refreshAll();
        });
}

//==============================================================================
// IMPORTAR cena do SuperRack (.sprk)
namespace
{
    struct SprkFound
    {
        std::map<juce::String, juce::PluginDescription> found;
        juce::StringArray missing;
    };

    SprkFound findSprkPlugins (const SuperRackImport& imp, PluginCatalog& catalog, juce::KnownPluginList& known,
                               const std::vector<PluginCatalog::Entry>& entries,
                               std::function<void (const juce::String&, double)> progress)
    {
        SprkFound res;
        auto lookup = [&known] (const SuperRackImport::PlugInfo& p, juce::PluginDescription& out)
        {
            // 1) Waves pelo código de 4 letras do SuperRack (o nome curto da cena, ex. "SSL CH", não bate com "SSLChannel Mono")
            if (p.isWaves() && p.fourcc.length() == 4)
            {
                const auto types = known.getTypes();
                for (int pass = 0; pass < 2; ++pass)
                    for (auto& d : types)
                    {
                        const bool vst3 = d.pluginFormatName == "VST3";
                        if (pass == 0 ? (vst3 && Vst3QuickList::wavesCodeOf (d) == p.fourcc)
                                      : (! vst3 && d.fileOrIdentifier.contains ("," + p.fourcc + ",")))   // AU no Mac: aufx,QDZM,ksWV
                        { out = d; return true; }
                    }
            }
            juce::StringArray cands;
            if (p.isWaves())
            {
                if (p.wavesFlavour().isNotEmpty()) cands.add (p.name + " " + p.wavesFlavour());
                cands.addArray ({ p.name + " Stereo", p.name + " Mono", p.name });
            }
            else cands.add (p.name);
            const auto types = known.getTypes();
            for (auto& c : cands)
                for (int pass = 0; pass < 2; ++pass)
                    for (auto& d : types)
                        if (! d.isInstrument && d.name.trim().equalsIgnoreCase (c)
                            && (pass == 1 || d.pluginFormatName == "VST3")
                            && (! p.isWaves() || d.manufacturerName.containsIgnoreCase ("Waves")))
                        { out = d; return true; }
            return false;
        };

        const auto wanted = imp.distinctPlugins();
        for (size_t i = 0; i < wanted.size(); ++i)
        {
            const auto& p = wanted[i];
            if (progress) progress ("Procurando " + p.name + " (" + p.vendor + ")", (double) i / (double) juce::jmax ((size_t) 1, wanted.size()));
            juce::PluginDescription d;
            if (lookup (p, d)) { res.found[p.key()] = d; continue; }

            std::vector<PluginCatalog::Entry> cand;
            for (auto& e : entries)
            {
                const auto fn = juce::File (e.identifier).getFileName();
                if (p.isWaves())
                {
                    // Mac: cada plugin Waves também existe como AU, identificado pelo mesmo código (rápido de ler)
                    if (e.formatName != "VST3" && p.fourcc.length() == 4 && e.identifier.contains ("," + p.fourcc + ","))
                        cand.insert (cand.begin(), e);
                    else if (fn.startsWithIgnoreCase ("WaveShell") && e.formatName == "VST3" && ! fn.containsIgnoreCase ("ARA"))
                        cand.push_back (e);
                }
                else if (e.name.equalsIgnoreCase (p.name) || e.name.endsWithIgnoreCase (" " + p.name)
                         || e.name.equalsIgnoreCase (p.vendor + " " + p.name))
                    cand.push_back (e);
            }
            std::stable_sort (cand.begin(), cand.end(), [] (const PluginCatalog::Entry& a, const PluginCatalog::Entry& b)
            {
                if ((a.formatName == "VST3") != (b.formatName == "VST3")) return a.formatName == "VST3";
                return juce::File (a.identifier).getFileName().compareNatural (juce::File (b.identifier).getFileName()) > 0;   // versão mais nova primeiro
            });
            // o AU com o mesmo código Waves vem antes do WaveShell (no Mac ler o WaveShell inteiro demora demais)
            if (p.isWaves() && p.fourcc.length() == 4)
                std::stable_partition (cand.begin(), cand.end(), [&p] (const PluginCatalog::Entry& e)
                                       { return e.formatName != "VST3" && e.identifier.contains ("," + p.fourcc + ","); });
            bool ok = false;
            for (size_t k = 0; k < cand.size() && k < 3 && ! ok; ++k)
            {
                if (cand[k].crashedBefore) continue;
                juce::String err;
                catalog.resolve (cand[k], err);
                ok = lookup (p, d);
            }
            if (ok) res.found[p.key()] = d;
            else res.missing.addIfNotAlreadyThere (p.name + (p.vendor.isNotEmpty() ? " (" + p.vendor + ")" : juce::String()));
        }
        if (progress) progress ("Montando os racks...", 1.0);
        return res;
    }

    struct SprkProgress : public juce::ThreadWithProgressWindow
    {
        SprkProgress (std::function<SprkFound (std::function<void (const juce::String&, double)>)> j,
                      std::function<void (const SprkFound&)> d)
            : juce::ThreadWithProgressWindow ("Importando cena do SuperRack...", true, false), job (std::move (j)), done (std::move (d)) {}
        void run() override
        {
            result = job ([this] (const juce::String& s, double p) { setStatusMessage (s); setProgress (p); });
        }
        void threadComplete (bool) override
        {
            auto d = done; auto r = result;
            delete this;
            d (r);
        }
        std::function<SprkFound (std::function<void (const juce::String&, double)>)> job;
        std::function<void (const SprkFound&)> done;
        SprkFound result;
    };
}

void MainComponent::importSuperRack()
{
   #if JUCE_WINDOWS
    juce::File dir ("C:\\Users\\Public\\Waves Audio\\SuperRack Performer\\Sessions");
   #else
    juce::File dir ("/Users/Shared/Waves Audio/SuperRack Performer/Sessions");
   #endif
    if (! dir.isDirectory()) dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Importar cena do SuperRack", dir, "*.sprk");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            const juce::String nl = juce::String::charToString (10);
            confirm ("IMPORTAR SUPERRACK",
                     "A cena \"" + f.getFileNameWithoutExtension() + "\" vai substituir o show atual (racks, plugins e snapshots)." + nl
                     + "O patch de entradas e saídas e as cores também vêm da cena."_t + nl + nl + "Continuar?",
                     [this, f] { runSuperRackImport (f, true); });
        });
}

juce::String MainComponent::runSuperRackImport (const juce::File& f, bool background)
{
    auto imp = std::make_shared<SuperRackImport>();
    juce::String err;
    if (! imp->load (f, err))
    {
        if (background) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "IMPORTAR SUPERRACK", err);
        juce::Logger::writeToLog ("Importar SuperRack: " + err);
        return "ERRO: " + err;
    }
    const auto entries = catalog->getEntries();   // lista na thread da interface
    auto job = [this, imp, entries] (std::function<void (const juce::String&, double)> progress)
    {
        return findSprkPlugins (*imp, *catalog, engine.getKnownPlugins(), entries, progress);
    };

    auto finish = [this, imp, f, background] (const SprkFound& res) -> juce::String
    {
        juce::ValueTree cur ("CUR");
        for (int i = 0; i < maxRacks; ++i)
            if (engine.getRack (i).used.load()) cur.appendChild (show.captureRack (i, false), nullptr);

        const auto tree = imp->buildShow (res.found, cur);
        closeAllPlugins();
        show.fromTree (tree);
        show.showFile = juce::File();
        show.showName = imp->sessionName;
        show.markDirty();
        selectedSnapshot = show.current;
        selectedRack = 0;
        selectedSlot = 0;
        refreshAll();

        const juce::String nl = juce::String::charToString (10);
        const int totalPl = (int) imp->distinctPlugins().size();
        juce::String rep;
        rep << "Cena \"" << imp->sessionName << "\" importada." << nl << nl
            << "Racks: " << imp->numRacks << nl
            << "Plugins: " << (totalPl - res.missing.size()) << " de " << totalPl << " encontrados neste computador" << nl
            << "Snapshots: " << imp->countSnapshots() << (imp->countSnapshots() == 0 ? " (a cena só tinha o estado atual)"_t : "") << nl;
        if (! res.missing.isEmpty())
            rep << nl << "Não encontrados (instale ou confira o nome): "_t << res.missing.joinIntoString (", ") << nl;
        for (auto& w : imp->warnings) rep << nl << w << nl;
        if (show.lastError.isNotEmpty()) rep << nl << show.lastError << nl;
        if (imp->patchedRacks > 0)
            rep << nl << "Patch de entradas e saídas importado em "_t << imp->patchedRacks << " racks: confira na página PATCH se a interface é a mesma."_t;
        else
            rep << nl << "A cena não tinha patch de entradas e saídas: o patch atual foi mantido."_t;
        juce::Logger::writeToLog ("Importar SuperRack: " + rep.replace (nl, " | "));
        for (auto& [k, d] : res.found)
            juce::Logger::writeToLog ("  plugin " + k + " -> " + d.name + " (" + d.pluginFormatName + ", " + juce::File (d.fileOrIdentifier).getFileName() + ")");
        if (background)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "IMPORTAR SUPERRACK", rep);
        return rep;
    };

    if (! background)
        return finish (job (nullptr));

    (new SprkProgress (job, [finish] (const SprkFound& r) { finish (r); }))->launchThread();
    return {};
}

//==============================================================================
namespace
{
    struct UpdateDownload : public juce::ThreadWithProgressWindow
    {
        UpdateDownload (Updater::Info i, std::function<void (juce::File, juce::String)> d)
            : juce::ThreadWithProgressWindow ("Baixando o Mix Ao Vivo "_t + i.version + "...", true, true), info (std::move (i)), done (std::move (d)) {}
        void run() override
        {
            file = Updater::download (info, [this] (double p) { setProgress (p); return ! threadShouldExit(); }, error);
        }
        void threadComplete (bool cancelled) override
        {
            auto d = done; auto f = file; auto e = cancelled ? juce::String ("Cancelado.") : error;
            delete this;
            d (f, e);
        }
        Updater::Info info;
        std::function<void (juce::File, juce::String)> done;
        juce::File file;
        juce::String error;
    };
}

void MainComponent::checkForUpdates (bool manual)
{
    if (selfTesting) return;
    auto* cfg = props.getUserSettings();

    // A última atualização não terminou (o app abriu de novo na versão antiga)? Avisa uma vez e para de insistir.
    const auto tried = cfg->getValue ("updateTried");
    if (tried.isNotEmpty())
    {
        cfg->removeValue ("updateTried");
        if (Updater::compare (Updater::currentVersion(), tried) < 0)
        {
            cfg->setValue ("updateSkip", tried);
            cfg->saveIfNeeded();
            const juce::String nl = juce::String::charToString (10);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Atualização"_t,
                "A atualização para a versão "_t + tried + " não foi concluída e o app continua na "_t
                + Updater::currentVersion() + "." + nl + nl
                + "Ele não vai mais avisar dessa versão sozinho. Para tentar de novo: MENU > Procurar atualizações. "_t
                  "Ou baixe o instalador em github.com/"_t + Updater::repo + "/releases/latest");
            return;
        }
        cfg->saveIfNeeded();
    }

    juce::Component::SafePointer<MainComponent> safe (this);
    juce::Thread::launch ([safe, manual]
    {
        const auto info = Updater::check();
        juce::MessageManager::callAsync ([safe, manual, info]
        {
            if (safe == nullptr) return;
            // versão pulada: só avisa se a busca for pelo MENU
            if (! manual && info.version.isNotEmpty() && info.version == safe->props.getUserSettings()->getValue ("updateSkip"))
                return;
            if (! info.isNewer())
            {
                if (manual)
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Atualizações"_t,
                        info.ok && info.url.isNotEmpty() ? "Você já está na versão mais nova ("_t + Updater::currentVersion() + ")."
                                                         : info.error);
                return;
            }
            const juce::String nl = juce::String::charToString (10);
            auto notes = info.notes.trim();
            if (notes.length() > 600) notes = notes.substring (0, 600) + "...";
            auto opts = juce::MessageBoxOptions()
                            .withIconType (juce::MessageBoxIconType::InfoIcon)
                            .withTitle ("Nova versão: "_t + info.version)
                            .withMessage ("Você está na versão "_t + Updater::currentVersion() + "." + nl + nl
                                          + (notes.isNotEmpty() ? notes + nl + nl : juce::String())
                                          + "Para atualizar, o app fecha, instala e abre de novo sozinho (o show fica salvo). "
                                            "Não atualize no meio de um show."_t)
                            .withButton ("ATUALIZAR AGORA")
                            .withButton ("PULAR ESTA VERSÃO"_t)
                            .withButton ("DEPOIS")
                            .withAssociatedComponent (safe.getComponent());
            juce::AlertWindow::showAsync (opts, [safe, info] (int r)
            {
                if (safe == nullptr) return;
                auto* cfg = safe->props.getUserSettings();
                if (r == 2)   // PULAR ESTA VERSÃO
                {
                    cfg->setValue ("updateSkip", info.version);
                    cfg->saveIfNeeded();
                    return;
                }
                if (r != 1) return;
                (new UpdateDownload (info, [safe, info] (juce::File f, juce::String err)
                {
                    if (safe == nullptr) return;
                    juce::String e2;
                    if (f.existsAsFile() && Updater::install (f, e2))
                    {
                        auto* c = safe->props.getUserSettings();
                        c->setValue ("updateTried", info.version);   // na próxima abertura confere se trocou mesmo
                        c->saveIfNeeded();
                        safe->saveSettings();
                        juce::JUCEApplication::getInstance()->quit();
                        return;
                    }
                    if (err != "Cancelado.")
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Atualização"_t,
                                                                err.isNotEmpty() ? err : e2);
                }))->launchThread();
            });
        });
    });
}

void MainComponent::setLocked (bool l)
{
    auto finish = [this] (bool v)
    {
        locked = v;
        show.recallLocked = v && (UIHost::settings.lockSnapshots || UIHost::settings.lockUnattended);
        refreshAll();
    };
    if (! l && locked)
    {
        if (UIHost::settings.lockPassword && UIHost::settings.password.isNotEmpty())
            askText ("LOCK", "Senha para destravar:", {}, [this, finish] (const juce::String& t)
            {
                if (t == UIHost::settings.password) finish (false);
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "LOCK", "Senha errada.");
            });
        else
            confirm ("LOCK", "Destravar?", [finish] { finish (false); });
        return;
    }
    finish (l);
}

void MainComponent::applySettings()
{
    auto& st = UIHost::settings;
    engine.clipLevel = juce::Decibels::decibelsToGain (st.clipThresholdDb) * (st.clipThresholdDb >= 0.0f ? 0.999f : 1.0f);
    engine.clipHoldMs = st.clipHoldSec * 1000;
    engine.speedOfSound = st.speedOfSound;
    engine.alignAllRacks = st.alignAll;
    engine.soloOut = st.soloOut;
    engine.soloPre = st.soloPfl;
    engine.soloLevelDb = st.soloLevelDb;
    if (! selfTesting && ! st.soloDeviceChosen)
    {
        // primeira vez: o SOLO já sai no fone do computador (pedido do usuário)
        st.soloDeviceChosen = true;
        if (st.soloOut < 0)
            for (auto& d : SoloMonitor::deviceNames())
                if (d.containsIgnoreCase ("Realtek") || d.containsIgnoreCase ("Fone") || d.containsIgnoreCase ("Headphone"))
                    { st.soloDevice = d; break; }
    }
    if (st.soloDevice != soloDeviceApplied)
    {
        soloDeviceApplied = st.soloDevice;
        soloDeviceError = {};
        if (! engine.soloMonitor.open (st.soloDevice, engine.getSampleRate(), soloDeviceError))
            juce::Logger::writeToLog ("SOLO no fone do computador: " + soloDeviceError);
        else if (st.soloDevice.isNotEmpty())
            juce::Logger::writeToLog ("SOLO no fone do computador: " + engine.soloMonitor.getOpenName());
    }
    engine.updateDelays();
    show.historyMinutes = st.historyEvery ? st.historyMinutes : 0;
    show.historyOnStore = st.historyOnStore;
    show.recallLocked = locked && (st.lockSnapshots || st.lockUnattended);
    if (! selfTesting) juce::Logger::setCurrentLogger (st.logging ? appLogger : nullptr);
    st.save (*props.getUserSettings());
    selectedRack = juce::jmin (selectedRack, rackCount() - 1);
    overview1.updateLayout();
    overview2.updateLayout();
    resized();
    refreshAll();
}

//==============================================================================
void MainComponent::runUserKey (int key)
{
    if (! juce::isPositiveAndBelow (key, 16)) return;
    if (locked && UIHost::settings.lockUnattended) return;
    const auto k = show.userKeys[(size_t) key];
    switch (k.action)
    {
        case KeyAction::None: break;
        case KeyAction::NextSnapshot:   show.recallNext(); selectedSnapshot = show.current; break;
        case KeyAction::PrevSnapshot:   show.recallPrevious(); selectedSnapshot = show.current; break;
        case KeyAction::RecallSnapshot: show.recall (k.param); selectedSnapshot = show.current; break;
        case KeyAction::StoreSnapshot:  if (! locked && show.current >= 0) show.store (show.current); break;
        case KeyAction::TapTempo:       show.tapTempo(); break;
        case KeyAction::NextRack:       selectRack ((selectedRack + 1) % rackCount()); break;
        case KeyAction::PrevRack:       selectRack ((selectedRack + rackCount() - 1) % rackCount()); break;
        case KeyAction::MuteRack:       show.setMute (k.param, ! engine.getRack (k.param).mute.load()); break;
        case KeyAction::RackOn:         show.setOn (k.param, ! engine.getRack (k.param).on.load()); break;
        case KeyAction::MuteAll:
        {
            bool anyOn = false;
            for (int i = 0; i < maxRacks; ++i) anyOn = anyOn || (engine.getRack (i).used.load() && ! engine.getRack (i).mute.load());
            for (int i = 0; i < maxRacks; ++i) if (engine.getRack (i).used.load()) engine.getRack (i).mute = anyOn;
            show.touch();
            break;
        }
        case KeyAction::Undo:           if (! locked) show.undo(); break;
        case KeyAction::OpenHotPlugin:
        {
            const auto& hp = show.hotPlugins[(size_t) juce::jlimit (0, 11, k.param)];
            if (hp.isSet()) showPlugin (hp.rack, hp.slot);
            break;
        }
        case KeyAction::CloseAllWindows: closeAllPlugins(); break;
        case KeyAction::GoToPage:        goToPage ((Page) juce::jlimit (0, (int) Page::NumPages - 1, k.param)); break;
        case KeyAction::NumActions: break;
    }
    refreshAll();
}

void MainComponent::learnMidi (int key)  { learningMidi = key; learningKey = -1; refreshAll(); }
void MainComponent::learnKey (int key)   { learningKey = key; learningMidi = -1; grabKeyboardFocus(); refreshAll(); }

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (learningKey >= 0)
    {
        if (key != juce::KeyPress (juce::KeyPress::escapeKey))
            show.userKeys[(size_t) learningKey].keyPress = key.getTextDescription();
        learningKey = -1;
        show.markDirty();
        return true;
    }

    const auto text = key.getTextDescription();
    for (int i = 0; i < 16; ++i)
        if (show.userKeys[(size_t) i].keyPress.isNotEmpty()
            && juce::KeyPress::createFromDescription (show.userKeys[(size_t) i].keyPress) == key)
        {
            runUserKey (i);
            return true;
        }

    if (key == juce::KeyPress ('f', juce::ModifierKeys::commandModifier, 0)
        || key == juce::KeyPress (juce::KeyPress::F11Key))
    {
        if (auto* w = dynamic_cast<juce::ResizableWindow*> (getTopLevelComponent())) w->setFullScreen (! w->isFullScreen());
        return true;
    }
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0))
    {
        saveShowAs();
        return true;
    }
    if (key.getKeyCode() >= juce::KeyPress::F1Key && key.getKeyCode() <= juce::KeyPress::F6Key)
    {
        goToPage ((Page) (key.getKeyCode() - juce::KeyPress::F1Key));
        return true;
    }
    return false;
}

void MainComponent::handleMidi (const juce::MidiMessage& m)
{
    const int ch = m.getChannel();
    const auto* d = m.getRawData();

    if (learningMidi >= 0 && (m.isNoteOn() || m.isController() || m.isProgramChange()))
    {
        show.userKeys[(size_t) learningMidi].midi = (int) d[0] | ((int) d[1] << 8);
        learningMidi = -1;
        show.markDirty();
        return;
    }

    if (m.isProgramChange() && (show.midiChannel == 0 || show.midiChannel == ch))
    {
        // Program Change só chama snapshot se nenhuma user key usa essa mensagem
        bool usedByKey = false;
        for (auto& k : show.userKeys) usedByKey = usedByKey || k.midi == ((int) d[0] | ((int) d[1] << 8));
        if (! usedByKey)
        {
            show.handleProgramChange (m.getProgramChangeNumber());
            selectedSnapshot = show.current;
            refreshAll();
            return;
        }
    }

    const bool press = (m.isNoteOn() && m.getVelocity() > 0) || (m.isController() && m.getControllerValue() >= 64) || m.isProgramChange();
    if (! press) return;
    const int packed = (int) d[0] | ((int) d[1] << 8);
    for (int i = 0; i < 16; ++i)
        if (show.userKeys[(size_t) i].midi == packed)
            runUserKey (i);
}

//==============================================================================
void MainComponent::runSelfTest()
{
    selfTesting = true;
    juce::Logger::setCurrentLogger (appLogger);
    juce::Logger::writeToLog ("=== AUTOTESTE (racks) ===");
    for (auto& arg : juce::JUCEApplication::getCommandLineParameterArray())
        if (arg.startsWith ("--altura="))
        {
            forcedCanvasH = juce::jlimit (designH, maxDesignH, arg.fromFirstOccurrenceOf ("=", false, false).getIntValue());
            resized();
            juce::Logger::writeToLog ("Tela simulada: 1920x" + juce::String (forcedCanvasH));
        }
    show.autosaveEnabled = false; // não mexe no show do usuário
    juce::Logger::writeToLog ("Dispositivo: " + engine.getDeviceDescription());

    auto outDir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
   #if JUCE_MAC
                      .getChildFile ("Application Support")
   #endif
                      .getChildFile ("MixAoVivo").getChildFile ("autotest");
    outDir.createDirectory();

    auto step = std::make_shared<int> (0);
    auto hasPluginPtr = std::make_shared<bool> (false);

    // parâmetro usado no teste de recall: o primeiro contínuo (um liga/desliga transformaria 0,25 em 0)
    static const auto testParam = [] (juce::AudioPluginInstance* p) -> juce::AudioProcessorParameter*
    {
        if (p != nullptr)
            for (auto* prm : p->getParameters())
                if (prm->isAutomatable() && ! prm->isDiscrete() && ! prm->isBoolean())
                    return prm;
        return nullptr;
    };
    auto timerFn = std::make_shared<std::function<void()>>();
    *timerFn = [this, step, outDir, timerFn, hasPluginPtr]
    {
        bool& hasPlugin = *hasPluginPtr;
        const int s = (*step)++;
        bool done = false;
        auto ok = [] (bool cond, const juce::String& what) { juce::Logger::writeToLog ((cond ? "  OK   " : "  FALHA ") + what); };

        if (s == 0)
        {
            if (engine.getDeviceManager().getCurrentAudioDevice() == nullptr && ! engine.tryReopenDevice())
                juce::Logger::writeToLog ("  sem interface de áudio aberta"_t);
            auto res = AutoRouter::apply (show, nullptr, false);
            ok (res.numRacks > 0, "Auto-route: " + juce::String (res.numRacks) + " racks");
            engine.getRack (0).automixOn = true;
            engine.getRack (1).automixOn = true;
            engine.getRack (0).latencyGroup = 1;
            engine.getRack (1).latencyGroup = 1;
            engine.latencyGroups[0].units = 1;
            engine.latencyGroups[0].amount = 2.0f;
            engine.updateDelays();
            ok (engine.getRack (0).delaySamples.load() == juce::roundToInt (engine.getSampleRate() * 0.002),
                "Latency group 2 ms = " + juce::String (engine.getRack (0).delaySamples.load()) + " amostras");

            // Plugin: --plugin=<arquivo> na linha de comando, senão o primeiro efeito escaneado
            juce::Array<juce::PluginDescription> types;
            for (auto& arg : juce::JUCEApplication::getCommandLineParameterArray())
                if (arg.startsWith ("--plugin="))
                {
                    juce::OwnedArray<juce::PluginDescription> found;
                    for (auto* fmt : engine.getFormatManager().getFormats())
                        fmt->findAllTypesForFile (found, arg.fromFirstOccurrenceOf ("=", false, false).unquoted());
                    for (auto* d : found) types.add (*d);
                }
            catalog->refresh();
            ok (! catalog->getEntries().empty(), "Lista rápida de plugins: "_t + juce::String ((int) catalog->getEntries().size()) + " arquivos");
            for (auto& arg : juce::JUCEApplication::getCommandLineParameterArray())
                if (arg.startsWith ("--plugin="))
                    for (auto& en : catalog->getEntries())
                        if (juce::File (en.identifier) == juce::File (arg.fromFirstOccurrenceOf ("=", false, false).unquoted()))
                        {
                            juce::String err;
                            const auto r = catalog->resolve (en, err);
                            ok (! r.isEmpty(), "Abrir plugin da lista rápida: "_t + en.vendor + " / " + en.name + (err.isNotEmpty() ? " - " + err : juce::String()));
                        }
            // plugin que trava ao abrir: tem que ser bloqueado sem derrubar o app
            for (auto& arg : juce::JUCEApplication::getCommandLineParameterArray())
                if (arg.startsWith ("--risky="))
                {
                    PluginCatalog::Entry en;
                    en.formatName = "VST3";
                    en.identifier = arg.fromFirstOccurrenceOf ("=", false, false).unquoted();
                    en.name = juce::File (en.identifier).getFileNameWithoutExtension();
                    juce::String err;
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    const auto r = catalog->resolve (en, err);
                    ok (true, "Plugin " + en.name + " lido em processo separado ("
                              + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms): "
                              + (r.isEmpty() ? "bloqueado - " + err.upToFirstOccurrenceOf ("\n", false, false) : juce::String (r.size()) + " plugin(s)"));
                }
            {
                const auto fake = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mav_falso.vst3");
                fake.replaceWithText ("isto nao e um plugin");
                PluginCatalog::Entry en;
                en.formatName = "VST3"; en.identifier = fake.getFullPathName(); en.name = "falso";
                juce::String err;
                ok (catalog->resolve (en, err).isEmpty() && err.isNotEmpty(), "Arquivo de plugin inválido não derruba o app"_t);
                fake.deleteFile();
            }
            if (types.isEmpty()) types = engine.getKnownPlugins().getTypes();
            juce::PluginDescription testPlugin;
            for (auto& t : types)
                if (! t.isInstrument) { testPlugin = t; break; }

            if (testPlugin.name.isNotEmpty())
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                const auto err = engine.loadPlugin (0, 0, testPlugin);
                hasPlugin = err.isEmpty();
                ok (hasPlugin, "Carregar plugin " + testPlugin.name + " em " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0)
                                   + " ms" + (err.isNotEmpty() ? ": " + err : juce::String()));
                if (hasPlugin)
                {
                    auto* p0 = engine.getSlot (0, 0)->instance.get();
                    if (auto* prm = testParam (p0)) prm->setValue (0.25f);
                    engine.loadPlugin (1, 0, testPlugin);
                    engine.getRack (0).linkGroup = 1;
                    engine.getRack (1).linkGroup = 1;
                    show.hotPlugins[0] = { 0, 0 };
                }
            }
            else
                juce::Logger::writeToLog ("  (sem plugin para testar; use --plugin=<arquivo.vst3>)");
        }
        else if (s == 1) // (o áudio aplica os parâmetros entre um passo e outro, como no uso real)
        {
            show.snapshots.clear();
            show.current = -1;
            show.setInGain (0, 0.0f);
            show.storeNew ("Teste A");
            show.setInGain (0, -6.0f);
            show.setMute (1, true);
            if (hasPlugin)
            {
                if (auto* prm = testParam (engine.getSlot (0, 0)->instance.get())) prm->setValue (0.75f);
                engine.removePlugin (1, 0);
            }
        }
        else if (s == 2)
        {
            show.storeNew ("Teste B");
            show.recall (0);
        }
        else if (s == 3)
        {
            ok (std::abs (engine.getRack (0).inGainDb.load()) < 0.01f && ! engine.getRack (1).mute.load(), "Recall snapshot A");
            if (hasPlugin)
            {
                auto* prm = testParam (engine.getSlot (0, 0)->instance.get());
                ok (prm == nullptr || std::abs (prm->getValue() - 0.25f) < 0.02f, "Recall do estado do plugin (parâmetro 1 = "_t
                                                                               + (prm ? juce::String (prm->getValue(), 2) : juce::String ("-")) + ")");
                ok (engine.getSlot (1, 0) != nullptr, "Recall recarregou o plugin removido do rack 2");
                ok (engine.getRack (0).delaySamples.load() >= 0, "Latência rack 1: plugins "_t + juce::String (engine.getRackLatency (0))
                                                                  + " + atraso " + juce::String (engine.getRack (0).delaySamples.load()) + " amostras");
                openPlugin (0, 0);
                ok (isPluginOpen (0, 0), "Janela do plugin aberta");
            }
            show.recall (1);
            ok (std::abs (engine.getRack (0).inGainDb.load() + 6.0f) < 0.01f && engine.getRack (1).mute.load(), "Recall snapshot B");
            if (hasPlugin)
                ok (engine.getSlot (1, 0) == nullptr && ! isPluginOpen (1, 0), "Recall removeu o plugin do rack 2");
            show.recallSafe[0] = (juce::uint16) (1u << ScopeItem::InputGain);
            show.recall (0);
            ok (std::abs (engine.getRack (0).inGainDb.load() + 6.0f) < 0.01f, "Recall safe (Input Gain do rack 1 protegido)");
            show.recallSafe[0] = 0;
            show.recall (0);
            show.undo();
            ok (std::abs (engine.getRack (0).inGainDb.load() + 6.0f) < 0.01f, "Undo do recall");

            const auto f = outDir.getChildFile ("teste.mavshow");
            show.saveTo (f);
            const int before = (int) show.snapshots.size();
            show.loadFrom (f);
            ok ((int) show.snapshots.size() == before && engine.getRack (1).used.load(), "Salvar/abrir show (" + juce::String (before) + " snapshots)");

            // Copiar / colar rack (tudo e item por item) e plugin
            {
                const int dst = 6;
                show.copyRackToClipboard (0);
                show.pasteRack (dst, (1u << CopyItem::InGain));
                auto& rd = engine.getRack (dst);
                ok (std::abs (rd.inGainDb.load() + 6.0f) < 0.01f && rd.countPlugins() == 0 && rd.name != engine.getRack (0).name,
                    "Colar só o ganho de entrada (rack 1 -> 7)"_t);
                show.pasteRack (dst, CopyItem::everything);
                ok (rd.countPlugins() == engine.getRack (0).countPlugins() && rd.latencyGroup == engine.getRack (0).latencyGroup,
                    "Colar tudo (rack 1 -> 7): " + juce::String (rd.countPlugins()) + " plugins");
                if (hasPlugin)
                {
                    auto* prm = testParam (engine.getSlot (dst, 0)->instance.get());
                    auto* src = testParam (engine.getSlot (0, 0)->instance.get());
                    ok (prm == nullptr || src == nullptr || std::abs (prm->getValue() - src->getValue()) < 0.02f, "Colar tudo leva os ajustes do plugin");
                    show.copyPluginToClipboard (0, 0);
                    show.pastePlugin (dst, 3);
                    ok (engine.getSlot (dst, 3) != nullptr && show.pluginClipboardName().isNotEmpty(), "Copiar/colar um plugin (slot 1 -> slot 4)");
                }
                show.undo();
                ok (hasPlugin ? engine.getSlot (dst, 3) == nullptr : true, "Undo do colar");
                engine.clearRack (dst);
                engine.clearLiveTools (dst);
                show.rackClipboard = {};
                show.pluginClipboard = {};
            }
            show.tapTempo();
            selectedSnapshot = show.current;
        }
        else if (s >= 4 && s <= 19)
        {
            const int shot = s - 3;
            const Page pages[] = { Page::Overview1, Page::Overview1, Page::Overview1, Page::Overview2, Page::Rack, Page::Show, Page::Patch, Page::Setup, Page::Overview1, Page::Patch, Page::Show, Page::Show, Page::Setup, Page::Overview1, Page::Overview1, Page::Overview1 };
            const char* names[] = { "overview1", "overview1_automix", "overview1_all", "overview2", "rack", "show", "patch", "setup", "overview1_final", "patch_links", "show_snapshots", "show_recallsafe", "setup_settings", "overview1_ducker", "overview1_solo", "overview1_antimic" };
            if (shot == 2) { overview1.mode = 1; overview1.layer = 0; overview1.updateLayout(); }
            if (shot == 3) { overview1.mode = 0; overview1.layer = 4; overview1.updateLayout(); }
            if (shot == 9)
            {
                overview1.mode = 0; overview1.layer = 0; overview1.updateLayout();
                // Nomear direto na faixa: TAB salva e já abre o nome do próximo rack
                const auto old1 = engine.getRack (1).name;
                // a caixa aberta (sem depender do foco do sistema, que o teste pode não ter)
                auto openEditor = [this]() -> juce::TextEditor*
                {
                    std::function<juce::TextEditor* (juce::Component&)> find = [&find] (juce::Component& c) -> juce::TextEditor*
                    {
                        for (auto* ch : c.getChildren())
                        {
                            if (auto* te = dynamic_cast<juce::TextEditor*> (ch); te != nullptr && te->isVisible() && dynamic_cast<RackStrip*> (&c) != nullptr) return te;
                            if (ch->isVisible()) if (auto* te = find (*ch)) return te;
                        }
                        return nullptr;
                    };
                    return find (overview1);
                };
                if (auto* first = overview1.findStripForTest (0)) first->startRename();
                if (auto* e0 = openEditor()) { e0->setText (engine.getRack (0).name.isNotEmpty() ? engine.getRack (0).name : juce::String ("Rack 1"), false);
                                               e0->keyPressed (juce::KeyPress (juce::KeyPress::tabKey)); }   // rack 1 -> rack 2
                auto* ed = openEditor();
                if (ed != nullptr) { ed->setText ("TESTE TAB", false); ed->keyPressed (juce::KeyPress (juce::KeyPress::tabKey)); }
                auto* ed2 = openEditor();
                juce::Logger::writeToLog ("  (nomear: caixa 1 " + juce::String (ed != nullptr ? "ok" : "nenhuma") + ", nome \"" + engine.getRack (1).name
                                          + "\", caixa 2 " + (ed2 != nullptr ? (ed2 != ed ? "ok" : "mesma") : "nenhuma") + ")");
                ok (ed != nullptr && engine.getRack (1).name == "TESTE TAB" && ed2 != nullptr && ed2 != ed,
                    "Nomear rack com TAB (salva e abre o próximo)"_t);
                if (ed2 != nullptr) ed2->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                show.setRackName (1, old1.isNotEmpty() ? old1 : juce::String ("Rack 2"));
            }
            if (shot == 10) { engine.getRack (0).linkGroup = 1; engine.getRack (1).linkGroup = 1; engine.linkGroups[0].plugins = false; patchPage.showMode (1); }
            if (shot == 11)
            {
                selectedSnapshot = 0;
                show.snapshots[0].notes = "Entrada da banda";
                for (int r = 8; r < maxRacks; ++r) show.snapshots[0].scope[(size_t) r] = 0;
                showPage.showMode (1);
            }
            if (shot == 12)
            {
                for (int r = 0; r < 4; ++r) show.recallSafe[(size_t) r] = (juce::uint16) (1u << ScopeItem::InputGain);
                show.safeBpm = true;
                showPage.showMode (2);
            }
            if (shot == 13) setupPage.showMode (1);
            if (shot == 14)
            {
                engine.duckerOn = true;
                engine.getRack (0).duckRole = 1;
                for (int r = 1; r < 4; ++r) engine.getRack (r).duckRole = 2;
                overview1.layer = 0;
                overview1.setMode (2);
            }
            if (shot == 15) { engine.getRack (1).solo = true; overview1.setMode (3); }
            if (shot == 16)
            {
                engine.clearSolo();
                auto& r0 = engine.getRack (0);
                r0.afbMode = 1;
                r0.notchFreq[0] = 2512.0f; r0.notchGainDb[0] = -9.0f;
                r0.notchFreq[1] = 630.0f;  r0.notchGainDb[1] = -6.0f;
                auto& r1 = engine.getRack (1);
                r1.afbMode = 2;
                r1.notchFreq[0] = 4000.0f; r1.notchGainDb[0] = -12.0f;
                overview1.setMode (4);
            }
            goToPage (pages[shot - 1]);
            juce::MessageManager::callAsync ([this, shot, outDir, names]
            {
                juce::Image img (juce::Image::RGB, designW, canvas.getHeight(), true);
                {
                    juce::Graphics g (img);
                    g.fillAll (Colours::background);
                    canvas.paintEntireComponent (g, true);
                }
                juce::PNGImageFormat png;
                auto file = outDir.getChildFile (juce::String (shot).paddedLeft ('0', 2) + "_" + names[shot - 1] + ".png");
                file.deleteFile();
                if (auto os = file.createOutputStream()) png.writeImageToStream (img, *os);
            });
        }
        else
        {
            juce::Logger::writeToLog ("  CPU " + juce::String (engine.getCpuUsage() * 100.0, 1) + "% | latência "_t
                                      + juce::String (engine.getRoundTripLatencyMs(), 2) + " ms | xruns " + juce::String (engine.getXRunCount()));
            ok (engine.getRack (0).automixGain.load() >= 0.0f, "Automix ativo (ganho rack 1 = " + juce::String (engine.getRack (0).automixGain.load(), 3) + ")");
            // ---- DUCKER / SOLO / ANTI-MIC ----
            {
                constexpr int N = 4096;
                const double sr = 48000.0;
                juce::dsp::FFT fft (12);
                juce::HeapBlock<float> buf ((size_t) N * 2), mag ((size_t) N / 2);
                juce::Random rnd (1234);
                auto spectrum = [&] (std::function<float (int)> gen)
                {
                    for (int k = 0; k < N; ++k)
                        buf[k] = gen (k) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * k / (N - 1)));
                    for (int k = N; k < 2 * N; ++k) buf[k] = 0.0f;
                    fft.performFrequencyOnlyForwardTransform (buf.get(), true);
                    for (int k = 0; k < N / 2; ++k) mag[k] = 20.0f * std::log10 (buf[k] * 4.0f / N + 1.0e-9f);
                };
                const float twoPi = juce::MathConstants<float>::twoPi;
                spectrum ([&] (int k) { return 0.3f * std::sin (twoPi * 2500.0f * k / (float) sr) + 0.003f * (rnd.nextFloat() * 2.0f - 1.0f); });
                const float b = LiveTools::findFeedbackPeak (mag.get(), N / 2, sr, N, 1);
                const float f = b * (float) (sr / N);
                ok (b > 0 && std::abs (f - 2500.0f) < 6.0f, "ANTI-MIC detecta tom puro (2500 Hz -> " + juce::String (f, 1) + " Hz)");

                spectrum ([&] (int k)
                {
                    float v = 0.0f;
                    for (int h = 1; h <= 8; ++h) v += (0.3f / h) * std::sin (twoPi * 220.0f * h * k / (float) sr + 0.7f * h);
                    return v + 0.003f * (rnd.nextFloat() * 2.0f - 1.0f);
                });
                ok (LiveTools::findFeedbackPeak (mag.get(), N / 2, sr, N, 2) < 0.0f, "ANTI-MIC ignora nota com harmônicos (voz/instrumento)"_t);

                float c[5];
                LiveTools::peakingCoeffs (sr, 1000.0f, -12.0f, LiveTools::notchQ, c);
                const float at = LiveTools::responseDb (c, sr, 1000.0f), near = LiveTools::responseDb (c, sr, 1200.0f);
                ok (std::abs (at + 12.0f) < 0.3f && near > -1.0f, "Corte estreito: " + juce::String (at, 1) + " dB em 1 kHz, " + juce::String (near, 1) + " dB em 1,2 kHz");

                // salvar/abrir: papéis do ducker e cortes
                engine.getRack (2).duckRole = 2;
                engine.getRack (2).afbMode = 2;
                engine.getRack (2).notchFreq[3] = 1000.0f; engine.getRack (2).notchGainDb[3] = -9.0f;
                engine.duckDepthDb = -15.0f;
                const auto f2 = outDir.getChildFile ("teste_live.mavshow");
                show.saveTo (f2);
                engine.getRack (2).duckRole = 0; engine.clearNotches (2); engine.duckDepthDb = -12.0f;
                show.loadFrom (f2);
                auto& r2 = engine.getRack (2);
                float cut = 0.0f;
                for (auto& nf : r2.notchFreq) if (std::abs (nf.load() - 1000.0f) < 1.0f) cut = nf.load();
                ok (r2.duckRole.load() == 2 && r2.afbMode.load() == 2 && cut > 0.0f
                    && std::abs (engine.duckDepthDb.load() + 15.0f) < 0.01f,
                    "Salvar/abrir DUCKER e ANTI-MIC (papel " + juce::String (r2.duckRole.load()) + ", modo " + juce::String (r2.afbMode.load())
                    + ", corte " + juce::String (cut, 0) + " Hz, depth " + juce::String (engine.duckDepthDb.load(), 0) + ")");
                f2.deleteFile();

                // ---- BANDA AUTO ----
                {
                    juce::HeapBlock<float> wgt ((size_t) N / 2), pw ((size_t) N / 2);
                    for (int k = 0; k < N / 2; ++k) wgt[k] = (float) std::pow (10.0, BandAuto::kWeightDb ((float) (k * sr / N)) / 10.0);
                    auto profileOf = [&] (float amp, float bass)
                    {
                        juce::Random rr (77);
                        float lp = 0.0f;
                        spectrum ([&] (int) { const float x = rr.nextFloat() * 2.0f - 1.0f; lp += 0.02f * (x - lp); return amp * (x + bass * lp); });
                        for (int k = 0; k < N / 2; ++k) pw[k] = (float) std::pow (10.0, mag[k] / 10.0);
                        double band[BandAuto::numBands], wp = 0.0;
                        BandAuto::accumulate (pw.get(), wgt.get(), N / 2, sr, N, band, wp);
                        return BandAuto::makeProfile (band, wp);
                    };
                    const auto p1 = profileOf (0.1f, 0.0f), p2 = profileOf (0.2f, 0.0f), p3 = profileOf (0.1f, 8.0f);
                    float toneDiff = 0.0f;
                    for (int b = 0; b < BandAuto::numBands; ++b) toneDiff = juce::jmax (toneDiff, std::abs (p1.toneDb[b] - p2.toneDb[b]));
                    ok (std::abs (p2.levelDb - p1.levelDb - 6.02f) < 0.3f && toneDiff < 0.3f,
                        "BANDA AUTO mede volume: 2x mais alto = " + juce::String (p2.levelDb - p1.levelDb, 2) + " dB (timbre igual, dif. "_t
                        + juce::String (toneDiff, 2) + " dB)");
                    float refMax = -200.0f;
                    for (float t : p1.toneDb) refMax = juce::jmax (refMax, t);
                    const float eq0 = BandAuto::eqTarget (p3.toneDb[0], p1.toneDb[0], refMax);
                    ok (p3.toneDb[0] - p1.toneDb[0] > 3.0f && eq0 < -1.0f && eq0 >= -BandAuto::maxEqDb,
                        "BANDA AUTO mede timbre: grave a mais " + juce::String (p3.toneDb[0] - p1.toneDb[0], 1) + " dB -> EQ "
                        + juce::String (eq0, 1) + " dB");

                    float devs[] = { 4.0f, 0.0f, 0.5f, -0.5f };
                    const float common = BandAuto::median (devs, 4);
                    const float gLoud = BandAuto::gainTarget (4.0f, common), gSoft = BandAuto::gainTarget (-8.0f, common);
                    ok (std::abs (gLoud + 3.75f) < 0.01f && std::abs (gSoft - BandAuto::maxUpDb) < 0.01f
                        && std::abs (BandAuto::gainTarget (5.0f, 5.0f)) < 0.01f,
                        "BANDA AUTO volume: alto demais " + juce::String (gLoud, 2) + " dB, baixo demais " + juce::String (gSoft, 1)
                        + " dB (limite), banda toda junto 0 dB");

                    float c[5];
                    BandAuto::eqCoeffs (0, sr, 4.0f, c);
                    const float lo40 = LiveTools::responseDb (c, sr, 40.0f), lo5k = LiveTools::responseDb (c, sr, 5000.0f);
                    BandAuto::eqCoeffs (5, sr, -4.0f, c);
                    const float hi16k = LiveTools::responseDb (c, sr, 16000.0f), hi200 = LiveTools::responseDb (c, sr, 200.0f);
                    BandAuto::eqCoeffs (2, sr, 3.0f, c);
                    const float mid = LiveTools::responseDb (c, sr, 900.0f);
                    ok (std::abs (lo40 - 4.0f) < 0.6f && std::abs (lo5k) < 0.3f && std::abs (hi16k + 4.0f) < 0.6f && std::abs (hi200) < 0.3f
                        && std::abs (mid - 3.0f) < 0.2f,
                        "BANDA AUTO EQ: grave +4 -> " + juce::String (lo40, 1) + " dB, agudo -4 -> " + juce::String (hi16k, 1)
                        + " dB, médio +3 -> "_t + juce::String (mid, 1) + " dB");

                    auto& rb = engine.getRack (2);
                    rb.bandRefLevelDb = -18.5f; rb.bandRefTone[3] = -7.25f; rb.bandHasRef = true; rb.bandLock = true;
                    engine.bandAutoOn = true;
                    const auto f3 = outDir.getChildFile ("teste_banda.mavshow");
                    show.saveTo (f3);
                    engine.clearBandRefs(); rb.bandLock = false; engine.bandAutoOn = false;
                    show.loadFrom (f3);
                    ok (rb.bandHasRef.load() && std::abs (rb.bandRefLevelDb.load() + 18.5f) < 0.01f && std::abs (rb.bandRefTone[3].load() + 7.25f) < 0.01f
                        && rb.bandLock.load() && engine.bandAutoOn.load(),
                        "Salvar/abrir BANDA AUTO (ref " + juce::String (rb.bandRefLevelDb.load(), 1) + " dB, travado, ligado)");
                    engine.bandAutoOn = false;
                    engine.clearBandRefs(); rb.bandLock = false;
                    f3.deleteFile();
                }

                engine.getRack (0).solo = true;
                ok (engine.anySolo(), "SOLO ligado");
                engine.clearSolo();
                ok (! engine.anySolo(), "CLEAR SOLO");

                {   // CONTROLE PELO CELULAR: servidor local, página, estado, código e comando
                    PhoneRemote pr (*this);
                    const bool started = pr.start();
                    auto get = [&pr] (const juce::String& path) -> juce::String
                    {
                        juce::StreamingSocket cli;
                        if (! cli.connect ("127.0.0.1", pr.getPort(), 2000)) return {};
                        const juce::String req = "GET " + path + " HTTP/1.1\r\nHost: x\r\n\r\n";
                        cli.write (req.toRawUTF8(), (int) req.getNumBytesAsUTF8());
                        juce::MemoryBlock all; char chunk[4096];
                        while (cli.waitUntilReady (true, 2000) == 1) { const int n = cli.read (chunk, (int) sizeof (chunk), false); if (n <= 0) break; all.append (chunk, (size_t) n); }
                        return all.toString();
                    };
                    int usedRack = -1;
                    for (int i = 0; i < rackCount() && usedRack < 0; ++i) if (engine.getRack (i).used.load()) usedRack = i;
                    pr.refreshStateNow();
                    const auto pageResp = get ("/");
                    const auto state = get ("/api/state?k=" + pr.getToken());
                    const auto denied = get ("/api/state?k=errado");
                    const auto json = juce::JSON::parse (state.fromFirstOccurrenceOf ("\r\n\r\n", false, false));
                    ok (started && pageResp.startsWith ("HTTP/1.1 200") && pageResp.contains ("<html") && state.startsWith ("HTTP/1.1 200")
                            && json["racks"].isArray() && denied.startsWith ("HTTP/1.1 403"),
                        "Controle pelo celular: porta " + juce::String (pr.getPort()) + ", " + juce::String (json["racks"].size()) + " racks no estado, "
                            + pr.getUrls().joinIntoString (" "));
                    if (usedRack >= 0)
                    {
                        auto& rr = engine.getRack (usedRack);
                        const float g0 = rr.outGainDb.load(); const bool m0 = rr.mute.load();
                        juce::StringPairArray q; q.set ("a", "out"); q.set ("r", juce::String (usedRack)); q.set ("v", "-7.5");
                        pr.command (q);
                        juce::StringPairArray q2; q2.set ("a", "mute"); q2.set ("r", juce::String (usedRack)); q2.set ("v", m0 ? "0" : "1");
                        pr.command (q2);
                        ok (std::abs (rr.outGainDb.load() + 7.5f) < 0.01f && rr.mute.load() != m0, "Controle pelo celular: fader e MUTE no rack " + juce::String (usedRack + 1));
                        show.setOutGain (usedRack, g0); show.setMute (usedRack, m0);

                        // TELA COMPLETA (iPad / computador): página, estado com plugins, nome do rack e bypass
                        const auto fullPage = get ("/completo");
                        const auto fullState = juce::JSON::parse (get ("/api/state?full=1&k=" + pr.getToken()).fromFirstOccurrenceOf ("\r\n\r\n", false, false));
                        const auto firstRack = fullState["racks"][0];
                        const auto oldName = rr.name;
                        juce::StringPairArray q3; q3.set ("a", "rename"); q3.set ("r", juce::String (usedRack)); q3.set ("n", "Teste remoto");
                        pr.command (q3);
                        bool bypassOk = true;
                        for (int k = 0; k < slotsPerRack; ++k)
                            if (auto* sl = rr.owned[k].get())
                            {
                                const bool b0 = sl->bypassed.load();
                                juce::StringPairArray q4; q4.set ("a", "bypass"); q4.set ("r", juce::String (usedRack)); q4.set ("s", juce::String (k)); q4.set ("v", b0 ? "0" : "1");
                                pr.command (q4);
                                bypassOk = sl->bypassed.load() != b0;
                                show.setBypass (usedRack, k, b0);
                                // ajuste de parâmetro pela tela RACK do aparelho
                                const auto& prm = sl->instance->getParameters();
                                for (int pi = 0; pi < prm.size(); ++pi)
                                    if (prm[pi]->isAutomatable() && ! prm[pi]->isBoolean())
                                    {
                                        const float old = prm[pi]->getValue();
                                        const float want = old > 0.5f ? 0.25f : 0.75f;
                                        juce::StringPairArray q5; q5.set ("a", "param"); q5.set ("r", juce::String (usedRack)); q5.set ("s", juce::String (k));
                                        q5.set ("p", juce::String (pi)); q5.set ("v", juce::String (want));
                                        pr.command (q5);
                                        bypassOk = bypassOk && std::abs (prm[pi]->getValue() - old) > 0.01f && pr.buildParams (usedRack, k).contains ("\"p\"");
                                        prm[pi]->setValueNotifyingHost (old);
                                        break;
                                    }
                                break;
                            }
                        ok (fullPage.startsWith ("HTTP/1.1 200") && fullPage.contains ("OVERVIEW") && firstRack["p"].size() == slotsPerRack
                                && fullState["full"] == juce::var (true) && rr.name == "Teste remoto" && bypassOk,
                            "Controle remoto: tela completa (plugins, nome, bypass e ajuste de parâmetro pelo aparelho)"_t);

                        // PLUGIN no aparelho: abre a janela do plugin no PC, tira a foto e fecha
                        for (int k = 0; k < slotsPerRack; ++k)
                            if (auto* sl = rr.owned[k].get(); sl != nullptr && sl->instance != nullptr)
                            {
                                const bool wasOpen = isPluginOpen (usedRack, k);
                                auto* ed = remotePluginEditor (usedRack, k, true);
                                const auto shot = ed != nullptr ? PluginMirror::grab (*ed) : juce::Image();
                                const auto jpgSize = shot.isValid() ? PluginMirror::toJpeg (shot).getSize() : (size_t) 0;
                                const bool opened = ed != nullptr && isPluginOpen (usedRack, k);
                                remotePluginClose (usedRack, k);
                                ok (opened && isPluginOpen (usedRack, k) == wasOpen,
                                    "Controle remoto: plugin no aparelho (janela " + sl->getName() + ", foto "
                                        + (shot.isValid() ? juce::String (shot.getWidth()) + "x" + juce::String (shot.getHeight()) + ", "
                                                              + juce::String ((int) (jpgSize / 1024)) + " KB" : juce::String ("ainda sem imagem")) + ")");
                                break;
                            }
                        show.setRackName (usedRack, oldName);
                    }
                    pr.stop();
                }

                {   // SOLO no fone do computador (segunda saída, Windows Audio)
                    const auto pcOuts = SoloMonitor::deviceNames();
                    juce::String pick;
                    for (auto& d : pcOuts) if (d.containsIgnoreCase ("Realtek")) { pick = d; break; }
                    if (pick.isEmpty() && ! pcOuts.isEmpty()) pick = pcOuts[0];
                    juce::String err;
                    const bool opened = engine.soloMonitor.open (pick, engine.getSampleRate(), err);
                    juce::Thread::sleep (1500);
                    const int under = engine.soloMonitor.getUnderruns();
                    engine.soloMonitor.close();
                    ok (opened && under <= 3, "SOLO no fone do computador: " + pick + (opened ? " (falhas de buffer: " + juce::String (under) + ")" : " - " + err));
                }
            }

            {   // IMPORTAR SUPERRACK: conversão de preset VST3 (.vstpreset em base64) para o estado do JUCE
                juce::MemoryOutputStream vp;
                const char compBytes[] = "COMPONENTE-123", contBytes[] = "CTRL";
                vp.write ("VST3", 4); vp.writeInt (1);
                vp.write ("0123456789ABCDEF0123456789ABCDEF", 32);
                const juce::int64 listOff = 48 + 14 + 4;
                vp.writeInt64 (listOff);
                vp.write (compBytes, 14); vp.write (contBytes, 4);
                vp.write ("List", 4); vp.writeInt (2);
                vp.write ("Comp", 4); vp.writeInt64 (48); vp.writeInt64 (14);
                vp.write ("Cont", 4); vp.writeInt64 (62); vp.writeInt64 (4);
                juce::MemoryBlock st;
                const bool conv = SuperRackImport::vstPresetToJuceState (vp.getMemoryBlock(), st);
                bool same = false;
                if (auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize()))
                {
                    juce::MemoryBlock c1, c2;
                    c1.fromBase64Encoding (xml->getChildElementAllSubText ("IComponent", {}));
                    c2.fromBase64Encoding (xml->getChildElementAllSubText ("IEditController", {}));
                    same = c1 == juce::MemoryBlock (compBytes, 14) && c2 == juce::MemoryBlock (contBytes, 4);
                }
                ok (conv && same, "SuperRack: ajuste de plugin VST3 convertido sem perder nada");

                juce::MemoryBlock ws;
                const juce::String wx = "<PresetChunkXMLTree version=\"3\"><Preset Name=\"x\"><PresetHeader><PluginName>Q10</PluginName>"
                                        "<PluginSubComp>EQ3M</PluginSubComp><ActiveSetup>SETUP_A</ActiveSetup></PresetHeader></Preset></PresetChunkXMLTree>";
                bool wsOk = SuperRackImport::wavesPresetToJuceState (wx, ws);
                if (auto xml = juce::AudioProcessor::getXmlFromBinary (ws.getData(), (int) ws.getSize()))
                {
                    juce::MemoryBlock c;
                    c.fromBase64Encoding (xml->getChildElementAllSubText ("IComponent", {}));
                    wsOk = wsOk && c.getSize() > 28 && std::memcmp ((const char*) c.getData() + 12, "EQ3MsetA", 8) == 0
                                && std::memcmp ((const char*) c.getData() + 24, "XPst", 4) == 0;
                }
                ok (wsOk, "SuperRack: ajuste de plugin Waves convertido");
            }

            juce::Logger::writeToLog ("Capturas em " + outDir.getFullPathName());
            // termina na página RACK com o plugin do rack 1 embutido no meio
            closeAllPlugins();
            selectedRack = 0;
            selectedSlot = 0;
            goToPage (Page::Rack);
            ok (embedded.isVisible() && embedded.processor != nullptr, "Plugin embutido na página RACK"_t);
            ok (embedded.fits(), "Plugin dentro da área: "_t + embedded.describe());
            // janela pequena (notebook): o plugin tem que continuar dentro
            if (auto* top = getTopLevelComponent())
            {
                const auto oldBounds = top->getBounds();
                top->setSize (1000, 580);
                juce::Timer::callAfterDelay (900, [this, top, oldBounds, ok]
                {
                    ok (embedded.fits(), "Janela pequena, plugin dentro: " + embedded.describe());
                    juce::Timer::callAfterDelay (4000, [top, oldBounds] { top->setBounds (oldBounds); });
                    juce::Timer::callAfterDelay (5000, [this, ok]
                    {
                        ok (embedded.fits(), "Janela grande de novo: " + embedded.describe());
                        juce::Logger::writeToLog ("=== FIM DO ENCAIXE ===");
                        for (auto& arg : juce::JUCEApplication::getCommandLineParameterArray())
                            if (arg.startsWith ("--import="))
                            {
                                const juce::File sprk (arg.fromFirstOccurrenceOf ("=", false, false).unquoted());
                                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                                const auto rep = runSuperRackImport (sprk, false);
                                ok (rep.isNotEmpty() && ! rep.startsWith ("ERRO"), "SuperRack importado em "
                                    + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s");
                                juce::String racks;
                                for (int i = 0; i < 4; ++i)
                                {
                                    auto& r = engine.getRack (i);
                                    racks << "[" << r.name;
                                    for (int k = 0; k < slotsPerRack; ++k)
                                        if (auto* sl = engine.getSlot (i, k)) racks << " | " << k << ":" << sl->getName() << (sl->bypassed.load() ? " (bypass)" : "");
                                    racks << "] ";
                                }
                                juce::Logger::writeToLog ("  Racks importados: " + racks);
                                bool hasQ3 = false, wavesOk = false;
                                for (int k = 0; k < slotsPerRack; ++k)
                                    if (auto* sl = engine.getSlot (0, k))
                                        if (sl->instance != nullptr && sl->getName().startsWithIgnoreCase ("Q3"))
                                        {
                                            hasQ3 = true;
                                            for (auto* prm : sl->instance->getParameters())
                                                if (prm->getName (64) == "Band 1 On/Off") wavesOk = prm->getValue() > 0.5f;
                                        }
                                ok (engine.getRack (0).name.isNotEmpty() && engine.getRack (0).countPlugins() > 0, "SuperRack: rack 1 = " + engine.getRack (0).name);
                                if (hasQ3) ok (wavesOk, "SuperRack: ajuste do Q3 (Waves) aplicado (banda 1 ligada)");
                                // "não encontrados" no relatório = plugin da cena que não abriu neste computador
                                ok (! rep.contains ("Não encontrados"_t), "SuperRack: todos os plugins da cena encontrados");
                                juce::String io;
                                for (int i = 0; i < 32; ++i)
                                    if (engine.getRack (i).used.load())
                                    io << (i + 1) << " " << engine.getRack (i).name << " in " << engine.getRack (i).getInA().toString()
                                       << " out " << engine.getRack (i).getOutA().toString() << " cor " << engine.getRack (i).colour.toDisplayString (false) << "; ";
                                juce::Logger::writeToLog ("  Patch e cores: " + io);
                                juce::Logger::writeToLog ("=== FIM DO IMPORT ===");
                            }
                    });
                });
            }
            juce::Logger::writeToLog ("=== FIM DO AUTOTESTE ===");
            done = true;
        }

        if (! done)
            juce::Timer::callAfterDelay (s <= 2 ? 800 : 700, [timerFn] { (*timerFn)(); });
        else
            juce::Timer::callAfterDelay (300, [timerFn] { *timerFn = nullptr; });
    };
    juce::Timer::callAfterDelay (1500, [timerFn] { (*timerFn)(); });
}

} // namespace mav
