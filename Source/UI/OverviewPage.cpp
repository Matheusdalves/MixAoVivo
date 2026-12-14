// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "OverviewPage.h"

namespace mav
{

//==============================================================================
// Caixinha de explicação que aparece em cima do botão quando o mouse passa por ele.
class OverviewPage::HelpBubble : public juce::Component,
                                 private juce::Timer
{
public:
    HelpBubble() { setInterceptsMouseClicks (false, false); setAlwaysOnTop (true); }
    ~HelpBubble() override { for (auto& it : items) if (it.btn != nullptr) it.btn->removeMouseListener (this); }

    void attach (juce::Component& b, const juce::String& title, juce::Colour c, const juce::String& text)
    {
        items.push_back ({ &b, title, text, c });
        b.addMouseListener (this, false);
    }

    void paint (juce::Graphics& g) override
    {
        if (cur == nullptr) return;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float arrowH = 9.0f;
        auto box = below ? r.withTrimmedTop (arrowH) : r.withTrimmedBottom (arrowH);
        juce::Path p;
        p.addRoundedRectangle (box, 6.0f);
        const float ax = juce::jlimit (box.getX() + 14.0f, box.getRight() - 14.0f, arrowX);
        if (below) p.addTriangle (ax - 8.0f, box.getY() + 0.5f, ax + 8.0f, box.getY() + 0.5f, ax, r.getY());
        else       p.addTriangle (ax - 8.0f, box.getBottom() - 0.5f, ax + 8.0f, box.getBottom() - 0.5f, ax, r.getBottom());
        g.setColour (juce::Colour (0xf2181a1e));
        g.fillPath (p);
        g.setColour (cur->colour);
        g.strokePath (p, juce::PathStrokeType (1.5f));
        auto t = box.reduced (12.0f, 8.0f);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (cur->title, t.removeFromTop (20.0f), juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffd8dadd));
        g.setFont (juce::FontOptions (13.5f));
        g.drawFittedText (cur->text, t.toNearestInt(), juce::Justification::topLeft, 8, 1.0f);
    }

private:
    struct Item { juce::Component::SafePointer<juce::Component> btn; juce::String title, text; juce::Colour colour; };
    std::vector<Item> items;
    const Item* cur = nullptr;
    const Item* pending = nullptr;
    bool below = false;
    float arrowX = 0.0f;

    const Item* find (juce::Component* c) const
    {
        for (auto& it : items) if (it.btn.getComponent() == c) return &it;
        return nullptr;
    }
    void mouseEnter (const juce::MouseEvent& e) override { pending = find (e.eventComponent); startTimer (350); }
    void mouseExit (const juce::MouseEvent&) override    { hide(); }
    void mouseDown (const juce::MouseEvent&) override    { hide(); }
    void hide() { stopTimer(); pending = nullptr; cur = nullptr; setVisible (false); }

    void timerCallback() override
    {
        stopTimer();
        if (pending == nullptr || pending->btn == nullptr) return;
        auto* b = pending->btn.getComponent();
        // sobe até a tela escalada (canvas) para não ser cortada pela página
        auto* top = b->getParentComponent();
        for (auto* c = top; c != nullptr; c = c->getParentComponent())
            if (c->isTransformed()) { top = c; break; }
        if (top == nullptr) return;
        if (getParentComponent() != top) top->addChildComponent (this);
        cur = pending;

        const auto br = top->getLocalArea (b->getParentComponent(), b->getBounds());
        const int w = 340;
        juce::AttributedString as;   // altura do texto
        as.append (cur->text, juce::FontOptions (13.5f));
        juce::TextLayout tl; tl.createLayout (as, (float) w - 24.0f);
        const int h = (int) std::ceil (tl.getHeight()) + 20 + 16 + 9 + 6;
        const int x = juce::jlimit (8, juce::jmax (8, top->getWidth() - w - 8), br.getCentreX() - w / 2);
        below = br.getY() - h - 2 < 0;
        const int y = below ? br.getBottom() + 2 : br.getY() - h - 2;
        setBounds (x, y, w, h);
        arrowX = (float) (br.getCentreX() - x);
        toFront (false);
        setVisible (true);
        repaint();
    }
};


static constexpr int leftW = 112;

/** Painel do DUCKER: nível da voz (com o limiar) e quanto os racks ABAIXA estão baixando. */
class OverviewPage::DuckMeter : public juce::Component
{
public:
    explicit DuckMeter (RackEngine& e) : engine (e) {}
    void tick()
    {
        const float pk = engine.duckTriggerPeak.exchange (0.0f);
        const float db = juce::Decibels::gainToDecibels (pk, -70.0f);
        voice = db > voice ? db : juce::jmax (-70.0f, voice - 1.5f);
        const float gr = juce::Decibels::gainToDecibels (engine.duckGain.load(), -40.0f);
        if (std::abs (voice - shownV) > 0.3f || std::abs (gr - shownG) > 0.2f) { shownV = voice; shownG = gr; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const int w = getWidth();
        g.setFont (uiFont (10.0f));
        g.setColour (juce::Colour (0xff9a9ca0));
        g.drawText ("VOZ", 0, 0, w, 12, juce::Justification::centredLeft);
        g.drawText ("GR " + juce::String (shownG, 1), 0, 26, w, 12, juce::Justification::centredLeft);
        auto bar = [&g, w] (int y, float norm, juce::Colour c)
        {
            g.setColour (juce::Colour (0xff08090a));
            g.fillRect (0, y, w, 10);
            g.setColour (c);
            g.fillRect (1, y + 1, juce::roundToInt ((w - 2) * juce::jlimit (0.0f, 1.0f, norm)), 8);
        };
        const float th = engine.duckThreshDb.load();
        bar (13, (shownV + 70.0f) / 70.0f, shownV > th ? Colours::ducker : juce::Colour (0xff6a6c70));
        g.setColour (juce::Colours::white);
        const int tx = juce::roundToInt ((w - 2) * juce::jlimit (0.0f, 1.0f, (th + 70.0f) / 70.0f));
        g.fillRect (tx, 11, 2, 14);
        bar (39, -shownG / 40.0f, Colours::ducker);
    }
private:
    RackEngine& engine;
    float voice = -70.0f, shownV = -70.0f, shownG = 0.0f;
};

static void styleMode (Btn& b)
{
    b.offColour = juce::Colour (0xff121213);
    b.onColour = juce::Colour (0xff0c2a3e);
    b.border = juce::Colour (0xff5a5c60);
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.textColour = juce::Colour (0xffd8dadd);
    b.bold = false;
    b.fontSize = 17.0f;
    b.corner = 2.0f;
}

OverviewPage::OverviewPage (UIHost& h, bool second) : host (h)
{
    layer = second ? 1 : 0;
    addAndMakeVisible (racksBtn);
    styleMode (racksBtn);
    racksBtn.onClick = [this] { setMode (0); };

    // modos extras (botões menores)
    auto styleTool = [] (Btn& b, juce::Colour c)
    {
        styleMode (b);
        b.fontSize = 12.0f;
        b.onColour = c.darker (0.75f);
        b.onBorder = c;
        b.onText = c.brighter (0.4f);
    };
    styleTool (automixBtn, Colours::automix);
    styleTool (duckerBtn, Colours::ducker);
    styleTool (soloModeBtn, Colours::solo);
    styleTool (antiBtn, Colours::antimic);
    styleTool (bandModeBtn, Colours::bandauto);
    automixBtn.onClick = [this] { setMode (1); };
    duckerBtn.onClick = [this] { setMode (2); };
    soloModeBtn.onClick = [this] { setMode (3); };
    antiBtn.onClick = [this] { setMode (4); };
    bandModeBtn.onClick = [this] { setMode (5); };
    help = std::make_unique<HelpBubble>();
    help->attach (automixBtn, "AUTOMIX", Colours::automix,
                  "Para vários microfones de fala (palestra, culto, podcast). Divide o ganho entre eles: "_t
                  "quem está falando sobe e os outros baixam sozinhos, sem embolar nem dar microfonia. "_t
                  "Ligue o AM em cada rack de microfone e aperte AUTOMIX ENABLE."_t);
    help->attach (duckerBtn, "DUCKER", Colours::ducker,
                  "Abaixa a música quando alguém fala. Marque os microfones como VOZ e a música/playback "_t
                  "como ABAIXA: quando a VOZ passa do THRESH, os racks ABAIXA descem o DEPTH e voltam "
                  "depois do HOLD + RELEASE."_t);
    help->attach (soloModeBtn, "SOLO / PFL", Colours::solo,
                  "Escuta um rack no fone sem mexer no som do PA. Clique em SOLO no rack "
                  "(Ctrl+clique soma mais racks). Sai no fone do computador ou na saída escolhida em OUT. "_t
                  "PFL = som antes dos plugins, AFL = depois dos plugins e do fader."_t);
    help->attach (antiBtn, "ANTI-MIC", Colours::antimic,
                  "Anti-microfonia. LIVE: procura microfonia o tempo todo e corta só aquela frequência "_t
                  "com um filtro bem estreito (até 8 cortes por rack). FIXO: mantém os cortes e não cria "_t
                  "novos. OFF: desliga. Use LIVE na passagem de som e FIXO no show."_t);
    help->attach (bandModeBtn, "BANDA AUTO", Colours::bandauto,
                  "Segura a mix da banda igual à mix que você aprovou. Na passagem de som, com a banda tocando "_t
                  "do jeito que você gosta, aperte APRENDER (uns 30 s). Depois ligue o BANDA AUTO: se alguém "_t
                  "tocar mais alto ou mais baixo, o rack é corrigido devagar (volume de -9 a +3 dB e EQ largo de "_t
                  "até 4 dB). Ele só mede quando o instrumento toca. TRAVAR no rack: ele não mexe. Para mudar "_t
                  "o equilíbrio de propósito use o ganho de SAÍDA do rack ou APRENDER de novo."_t);
    for (auto* b : { &automixBtn, &duckerBtn, &soloModeBtn, &antiBtn, &bandModeBtn }) addAndMakeVisible (b);

    auto styleSmall = [] (Btn& b, juce::Colour c)
    {
        styleMode (b);
        b.fontSize = 11.0f;
        b.onColour = c.darker (0.75f);
        b.onBorder = c;
        b.onText = c.brighter (0.4f);
    };

    // AUTOMIX
    styleSmall (automixEnable, Colours::automix);
    automixEnable.setButtonText ("AUTOMIX ON");
    automixEnable.setTooltip ("Liga/desliga o automix geral");
    automixEnable.onClick = [this]
    {
        if (host.isLocked()) return;
        host.engine.automixEnabled = ! host.engine.automixEnabled.load();
        host.show.markDirty();
        refresh();
    };
    styleSmall (amReset, Colours::automix);
    amReset.setTooltip ("Todos os racks do automix em AUTO e peso 0 dB");
    amReset.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("AUTOMIX", "Voltar todos os racks do automix para AUTO e peso 0 dB?", [this]
        {
            for (int i = 0; i < maxRacks; ++i)
                if (host.engine.getRack (i).automixOn.load()) host.show.setAutomix (i, true, 0, 0.0f);
            host.refreshAll();
        });
    };

    // DUCKER
    duckMeter = std::make_unique<DuckMeter> (host.engine);
    addChildComponent (*duckMeter);
    for (auto* b : { &dkOn, &dkDepth, &dkThresh, &dkRelease, &dkHold }) styleSmall (*b, Colours::ducker);
    dkOn.onClick = [this] { if (host.isLocked()) return; host.engine.duckerOn = ! host.engine.duckerOn.load(); host.show.markDirty(); refresh(); };
    auto duckValue = [this] (Btn& b, std::atomic<float>& target, std::vector<float> values, juce::String unit, float scale)
    {
        b.onClick = [this, &b, &target, values, unit, scale]
        {
            juce::StringArray items;
            int cur = -1;
            for (size_t i = 0; i < values.size(); ++i)
            {
                items.add (juce::String (values[i] * scale, scale < 1.0f ? 1 : 0) + unit);
                if (std::abs (values[i] - target.load()) < 0.01f) cur = (int) i;
            }
            valueMenu (b, items, cur, [this, &target, values] (int i) { target = values[(size_t) i]; host.show.markDirty(); refresh(); });
        };
    };
    duckValue (dkDepth, host.engine.duckDepthDb, { -6.0f, -9.0f, -12.0f, -15.0f, -20.0f, -30.0f, -60.0f }, " dB", 1.0f);
    duckValue (dkThresh, host.engine.duckThreshDb, { -60.0f, -50.0f, -45.0f, -40.0f, -35.0f, -30.0f, -25.0f, -20.0f }, " dB", 1.0f);
    duckValue (dkRelease, host.engine.duckReleaseMs, { 200.0f, 400.0f, 600.0f, 1000.0f, 1500.0f, 2500.0f }, " s", 0.001f);
    duckValue (dkHold, host.engine.duckHoldMs, { 0.0f, 200.0f, 400.0f, 800.0f, 1500.0f }, " s", 0.001f);
    dkDepth.setTooltip ("Quanto os racks ABAIXA baixam");
    dkThresh.setTooltip ("Nível da voz que dispara o ducker (linha branca no medidor)"_t);
    dkRelease.setTooltip ("Tempo para a música voltar depois que a voz para"_t);
    dkHold.setTooltip ("Espera antes de voltar (evita sobe-desce entre palavras)");

    // SOLO
    for (auto* b : { &soloClear, &soloOutBtn, &soloPflBtn, &soloLevelBtn }) styleSmall (*b, Colours::solo);
    soloClear.onClick = [this] { host.engine.clearSolo(); host.refreshAll(); };
    soloOutBtn.onClick = [this] { if (! host.isLocked()) soloOutMenu(); };
    soloOutBtn.setTooltip ("Saída da interface onde você escuta o SOLO (fone)"_t);
    soloPflBtn.onClick = [this] { host.settings.soloPfl = ! host.settings.soloPfl; host.applySettings(); };
    soloPflBtn.setTooltip ("PFL: som que entra no rack (antes dos plugins). AFL: som que sai (depois dos plugins e do fader)");
    soloLevelBtn.onClick = [this]
    {
        const float v[] = { -20.0f, -12.0f, -6.0f, -3.0f, 0.0f, 3.0f, 6.0f, 10.0f };
        juce::StringArray items;
        int cur = -1;
        for (int i = 0; i < 8; ++i) { items.add (juce::String (v[i], 0) + " dB"); if (std::abs (v[i] - host.settings.soloLevelDb) < 0.01f) cur = i; }
        valueMenu (soloLevelBtn, items, cur, [this, v] (int i) { host.settings.soloLevelDb = v[i]; host.applySettings(); });
    };
    addChildComponent (soloMeter);
    soloMeter.horizontal = true;
    soloMeter.source = &host.engine.soloPeak;

    // ANTI-MIC
    for (auto* b : { &afbSens, &afbMax, &afbAllOff, &afbClearAll }) styleSmall (*b, Colours::antimic);
    afbSens.onClick = [this]
    {
        valueMenu (afbSens, { "BAIXA (só microfonia clara)"_t, "MÉDIA"_t, "ALTA (pega antes, pode cortar música)"_t }, host.engine.afbSensitivity.load(),
                   [this] (int i) { host.engine.afbSensitivity = i; host.show.markDirty(); refresh(); });
    };
    afbSens.setTooltip ("Sensibilidade do detector de microfonia");
    afbMax.onClick = [this]
    {
        const float v[] = { -6.0f, -9.0f, -12.0f, -18.0f, -24.0f };
        juce::StringArray items;
        int cur = -1;
        for (int i = 0; i < 5; ++i) { items.add (juce::String (v[i], 0) + " dB"); if (std::abs (v[i] - host.engine.afbMaxDepthDb.load()) < 0.01f) cur = i; }
        valueMenu (afbMax, items, cur, [this, v] (int i) { host.engine.afbMaxDepthDb = v[i]; host.show.markDirty(); refresh(); });
    };
    afbMax.setTooltip ("Corte máximo de cada filtro (cada microfonia repetida aprofunda 3 dB)"_t);
    afbAllOff.onClick = [this]
    {
        if (host.isLocked()) return;
        for (int i = 0; i < maxRacks; ++i) host.engine.getRack (i).afbMode = 0;
        host.show.markDirty();
        host.refreshAll();
    };
    afbClearAll.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("ANTI-MIC", "Apagar os cortes de microfonia de todos os racks?", [this]
        {
            for (int i = 0; i < maxRacks; ++i) host.engine.clearNotches (i);
            host.show.markDirty();
            host.refreshAll();
        });
    };

    // BANDA AUTO
    styleSmall (bandOnBtn, Colours::bandauto);
    styleSmall (bandLearnBtn, Colours::bandauto);
    styleSmall (bandClearBtn, Colours::bandauto);
    bandOnBtn.fontSize = 13.0f;
    bandOnBtn.setTooltip ("Liga/desliga o BANDA AUTO. Desligado, tudo volta a 0 dB na hora (sem pulo)."_t);
    bandOnBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        host.engine.bandAutoOn = ! host.engine.bandAutoOn.load();
        host.show.markDirty();
        refresh();
    };
    bandLearnBtn.setTooltip ("Com a banda tocando do jeito que você gosta: aprende o volume e o timbre de cada rack (termina sozinho em 30 s)"_t);
    bandLearnBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        auto& e = host.engine;
        if (e.bandLearn.load() != 0) { e.bandLearn = 2; refresh(); return; }   // CONCLUIR
        auto start = [this] { host.engine.bandLearnSeconds = 0.0f; host.engine.bandLearn = 1; refresh(); };
        if (e.countBandRefs() > 0)
            confirm ("BANDA AUTO", "Aprender de novo? A referência dos racks que tocarem agora será trocada."_t, start);
        else
            start();
    };
    bandClearBtn.setTooltip ("Apaga a mix aprendida de todos os racks"_t);
    bandClearBtn.onClick = [this]
    {
        if (host.isLocked()) return;
        confirm ("BANDA AUTO", "Apagar a mix aprendida de todos os racks?", [this]
        {
            host.engine.clearBandRefs();
            host.show.markDirty();
            host.refreshAll();
        });
    };

    for (auto* c : std::initializer_list<juce::Component*> { &bandOnBtn, &bandLearnBtn, &bandClearBtn })
        addChildComponent (c);

    for (auto* c : std::initializer_list<juce::Component*> { &automixEnable, &amReset, &dkOn, &dkDepth, &dkThresh, &dkRelease, &dkHold,
                                                              &soloClear, &soloOutBtn, &soloPflBtn, &soloLevelBtn, &afbSens, &afbMax, &afbAllOff, &afbClearAll })
        addChildComponent (c);

    // 0..3 camadas, 4 = ALL, 5 = CUSTOM
    const char* names[] = { "1-16", "17-32", "33-48", "49-64", "ALL", "CUSTOM" };
    for (int i = 0; i < 6; ++i)
    {
        auto* b = layerBtns.add (new Btn (names[i]));
        styleMode (*b);
        if (i < 5)
            b->onClick = [this, i] { layer = i; updateLayout(); };
        else
        {
            b->setTooltip ("Página personalizada (clique direito: escolher página 1-4 e editar)"_t);
            b->onClick = [this] { layer = 5 + customPage; updateLayout(); };
            b->onRightClick = [this, b] (const juce::MouseEvent&)
            {
                juce::PopupMenu m;
                for (int p = 0; p < 4; ++p) m.addItem (1 + p, "Página "_t + juce::String (p + 1), true, p == customPage);
                if (! host.isLocked())
                {
                    m.addSeparator();
                    m.addItem (10, "Editar página "_t + juce::String (customPage + 1) + "...");
                }
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (b), [this] (int r)
                {
                    if (r >= 1 && r <= 4) { customPage = r - 1; layer = 5 + customPage; updateLayout(); }
                    else if (r == 10) editCustomPage (customPage);
                });
            };
        }
        addAndMakeVisible (b);
    }

    for (int i = 0; i < 16; ++i)
        addChildComponent (strips.add (new RackStrip (host, RackStrip::Style::Vertical)));
    for (int i = 0; i < maxRacks; ++i)
    {
        auto* s = compact.add (new RackStrip (host, RackStrip::Style::Compact));
        s->setRack (i);
        addChildComponent (s);
    }
    updateLayout();
}

juce::Array<int> OverviewPage::visibleRacks() const
{
    juce::Array<int> v;
    const int n = host.rackCount();
    if (layer < 4)       for (int i = 0; i < 16; ++i) { if (layer * 16 + i < n) v.add (layer * 16 + i); }
    else if (layer == 4) for (int i = 0; i < n; ++i) v.add (i);
    else                 for (auto r : host.show.customPages[(size_t) (layer - 5)]) v.add (r);
    return v;
}

OverviewPage::~OverviewPage() = default;

void OverviewPage::showRack (int rack)
{
    if (layer == 4 || visibleRacks().contains (rack)) return;
    layer = rack / 16;
    updateLayout();
}

void OverviewPage::updateLayout()
{
    // CONFIGURATION (SETUP): camadas acima do número de racks ficam desligadas
    for (int i = 0; i < 4; ++i) layerBtns[i]->setEnabled (i * 16 < host.rackCount());
    if (layer < 4 && layer * 16 >= host.rackCount()) layer = 0;
    racksBtn.setOn (mode == 0);
    automixBtn.setOn (mode == 1);
    duckerBtn.setOn (mode == 2);
    soloModeBtn.setOn (mode == 3);
    antiBtn.setOn (mode == 4);
    bandModeBtn.setOn (mode == 5);
    for (int i = 0; i < layerBtns.size(); ++i)
        layerBtns[i]->setOn (i < 5 ? i == layer : layer >= 5);
    layerBtns[5]->subText = layer >= 5 ? "PAGE " + juce::String (layer - 4) : juce::String();

    automixEnable.setVisible (mode == 1);
    amReset.setVisible (mode == 1);
    for (auto* c : std::initializer_list<juce::Component*> { &dkOn, &dkDepth, &dkThresh, &dkRelease, &dkHold, duckMeter.get() })
        c->setVisible (mode == 2);
    for (auto* c : std::initializer_list<juce::Component*> { &soloClear, &soloOutBtn, &soloPflBtn, &soloLevelBtn, &soloMeter })
        c->setVisible (mode == 3);
    for (auto* c : std::initializer_list<juce::Component*> { &afbSens, &afbMax, &afbAllOff, &afbClearAll })
        c->setVisible (mode == 4);
    for (auto* c : std::initializer_list<juce::Component*> { &bandOnBtn, &bandLearnBtn, &bandClearBtn })
        c->setVisible (mode == 5);

    const auto racks = visibleRacks();
    const bool all = layer == 4 && mode == 0;
    for (int i = 0; i < 16; ++i)
    {
        auto* s = strips[i];
        const int r = (! all && i < racks.size()) ? racks[i] : -1;
        s->setVisible (r >= 0);
        if (r >= 0) { s->setRack (r); s->setView (mode); }
    }
    if (layer == 4 && mode != 0) // ALL num modo extra: os 16 primeiros racks que participam
    {
        int n = 0;
        for (int i = 0; i < host.rackCount() && n < 16; ++i)
        {
            auto& R = host.engine.getRack (i);
            const bool take = mode == 1 ? R.automixOn.load() : mode == 2 ? R.duckRole.load() != 0 : R.used.load();
            if (take) { strips[n]->setRack (i); strips[n]->setView (mode); strips[n]->setVisible (true); ++n; }
        }
        for (; n < 16; ++n) strips[n]->setVisible (false);
    }
    for (int i = 0; i < compact.size(); ++i) compact[i]->setVisible (all && i < host.rackCount());
    resized();
    refresh();
}

void OverviewPage::valueMenu (Btn& anchor, const juce::StringArray& items, int current, std::function<void (int)> chosen)
{
    if (host.isLocked()) return;
    juce::PopupMenu m;
    for (int i = 0; i < items.size(); ++i) m.addItem (i + 1, items[i], true, i == current);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anchor), [chosen] (int r) { if (r > 0) chosen (r - 1); });
}

void OverviewPage::soloOutMenu()
{
    const auto names = host.engine.getOutputNames();
    juce::PopupMenu m, mono, stereo;
    m.addSectionHeader ("SAÍDA DO SOLO (FONE)"_t);
    m.addItem (1, "Nenhuma", true, host.settings.soloOut < 0 && host.settings.soloDevice.isEmpty());
    const auto pcOuts = SoloMonitor::deviceNames();
    m.addSectionHeader ("FONE / ALTO-FALANTE DO COMPUTADOR"_t);
    for (int i = 0; i < pcOuts.size(); ++i)
        m.addItem (30000 + i, pcOuts[i], true, pcOuts[i] == host.settings.soloDevice);
    if (pcOuts.isEmpty()) m.addItem (2, "(nenhuma saída do Windows encontrada)"_t, false, false);
    m.addSectionHeader ("SAÍDAS DA INTERFACE"_t);
    const auto cur = IOSel::decode (host.settings.soloDevice.isEmpty() ? host.settings.soloOut : -1);
    for (int ch = 0; ch + 1 < names.size(); ch += 2)
        stereo.addItem (10000 + ch, juce::String (ch + 1) + "-" + juce::String (ch + 2) + "   " + names[ch] + " / " + names[ch + 1], true,
                        cur.isValid() && cur.stereo && cur.channel == ch);
    for (int ch = 0; ch < names.size(); ++ch)
        mono.addItem (20000 + ch, juce::String (ch + 1) + "   " + names[ch], true, cur.isValid() && ! cur.stereo && cur.channel == ch);
    m.addSubMenu ("Estéreo"_t, stereo, names.size() > 1);
    m.addSubMenu ("Mono", mono, names.size() > 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&soloOutBtn), [this, pcOuts] (int r)
    {
        if (r == 0) return;
        if (r >= 30000)
        {
            host.settings.soloDevice = pcOuts[r - 30000];
            host.settings.soloOut = -1;
            host.applySettings();
            refresh();
            return;
        }
        host.settings.soloDevice = {};
        IOSel sel;
        if (r >= 20000) { sel.channel = r - 20000; sel.stereo = false; }
        else if (r >= 10000) { sel.channel = r - 10000; sel.stereo = true; }
        host.settings.soloOut = r == 1 ? -1 : sel.encode();
        host.applySettings();
    });
}

void OverviewPage::refresh()
{
    automixEnable.setOn (host.engine.automixEnabled.load());

    auto& e = host.engine;
    dkOn.setOn (e.duckerOn.load());
    dkDepth.setButtonText ("DEPTH " + juce::String (e.duckDepthDb.load(), 0));
    dkThresh.setButtonText ("THRESH " + juce::String (e.duckThreshDb.load(), 0));
    dkRelease.setButtonText ("RELEASE " + juce::String (e.duckReleaseMs.load() / 1000.0f, 1) + "s");
    dkHold.setButtonText ("HOLD " + juce::String (e.duckHoldMs.load() / 1000.0f, 1) + "s");

    const bool anySolo = e.anySolo();
    soloClear.setOn (anySolo);
    const auto so = IOSel::decode (host.settings.soloOut);
    if (host.settings.soloDevice.isNotEmpty())
    {
        const bool okPc = host.engine.soloMonitor.isOpen();
        soloOutBtn.setButtonText (okPc ? "OUT: FONE PC" : "OUT: FONE PC (ERRO)");
        soloOutBtn.textColour = okPc ? juce::Colour (0xffd8dadd) : Colours::warn;
        soloOutBtn.setTooltip (okPc ? "Solo saindo em: "_t + host.engine.soloMonitor.getOpenName()
                                    : "Não abriu "_t + host.settings.soloDevice + ": " + host.soloDeviceError);
    }
    else
    {
        soloOutBtn.setButtonText (so.isValid() ? "OUT " + so.toString() : juce::String ("OUT: -"));
        soloOutBtn.textColour = so.isValid() ? juce::Colour (0xffd8dadd) : Colours::warn;
        soloOutBtn.setTooltip ("Onde você escuta o SOLO: fone do computador ou uma saída da interface"_t);
    }
    soloPflBtn.setButtonText (host.settings.soloPfl ? "PFL (antes)" : "AFL (depois)");
    soloLevelBtn.setButtonText ("LEVEL " + juce::String (host.settings.soloLevelDb, 0) + " dB");

    const juce::String sens[] = { "BAIXA", "MÉDIA"_t, "ALTA" };
    afbSens.setButtonText ("SENS " + sens[juce::jlimit (0, 2, e.afbSensitivity.load())]);
    afbMax.setButtonText ("MAX " + juce::String (e.afbMaxDepthDb.load(), 0) + " dB");
    int live = 0, cuts = 0;
    for (int i = 0; i < maxRacks; ++i) { live += e.getRack (i).afbMode.load() == 1 ? 1 : 0; cuts += e.countNotches (i); }
    afbInfo = juce::String (live) + " em LIVE\n" + juce::String (cuts) + " cortes";
    if (mode == 4) repaint (0, 0, leftW, 440);

    bandOnBtn.setOn (e.bandAutoOn.load());
    bandOnBtn.setButtonText (e.bandAutoOn.load() ? "BANDA AUTO ON" : "BANDA AUTO OFF");
    const bool learning = e.bandLearn.load() != 0;
    bandLearnBtn.setOn (learning);
    bandLearnBtn.setButtonText (learning ? "CONCLUIR" : "APRENDER");
    bandLearnBtn.subText = learning ? "aprendendo " + juce::String ((int) e.bandLearnSeconds.load()) + " / 30 s" : juce::String();
    int refs = 0, playing = 0, locked = 0;
    for (int i = 0; i < maxRacks; ++i)
    {
        auto& R = e.getRack (i);
        if (! R.used.load()) continue;
        refs += R.bandHasRef.load() ? 1 : 0;
        playing += R.bandActive.load() ? 1 : 0;
        locked += R.bandLock.load() ? 1 : 0;
    }
    bandInfo = juce::String (refs) + " racks com ref\n" + juce::String (playing) + " tocando, " + juce::String (locked) + " travados";
    if (! learning && e.bandLearnDone.load() > 0)
        bandInfo << "\naprendeu " << e.bandLearnedRacks.load() << " racks";
    if (mode == 5) repaint (0, 0, leftW, 440);
    for (auto* s : strips)  if (s->isVisible()) s->refresh();
    for (auto* s : compact) if (s->isVisible()) s->refresh();
}

void OverviewPage::tick()
{
    if (mode == 2 && duckMeter != nullptr) duckMeter->tick();
    if (mode == 3) soloMeter.tick();
    if (mode == 4 && (++afbTicks % 15) == 0) refresh();
    if (mode == 5 && (++bandTicks % 8) == 0) refresh();
    if (host.engine.bandLearnDone.load() != bandLearnSeen)
    {
        bandLearnSeen = host.engine.bandLearnDone.load();   // acabou um APRENDER: mostra o resultado
        refresh();
    }
    for (auto* s : strips)  if (s->isVisible()) s->tick();
    for (auto* s : compact) if (s->isVisible()) s->tick();
}

void OverviewPage::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff1a1a1b));
    g.fillRect (0, 0, leftW, getHeight());
    g.setColour (juce::Colour (0xff2e3033));
    g.drawRect (0, 0, leftW, getHeight(), 1);
    g.setColour (juce::Colour (0xffc9cbcf));
    g.setFont (uiFont (15.0f));
    g.drawText ("MODE", 0, 10, leftW, 18, juce::Justification::centred);
    g.drawText ("LAYERS", 0, 518 + juce::jmax (0, getHeight() - 945), leftW, 18, juce::Justification::centred);
    if (mode == 4)
    {
        g.setColour (juce::Colour (0xff9a9ca0));
        g.setFont (uiFont (11.0f));
        g.drawFittedText (afbInfo, 10, 362, leftW - 20, 30, juce::Justification::centred, 2);
    }
    if (mode == 5)
    {
        g.setColour (juce::Colour (0xff9a9ca0));
        g.setFont (uiFont (11.0f));
        g.drawFittedText (bandInfo, 10, 344, leftW - 20, 48, juce::Justification::centred, 3);
    }
    if (mode == 3)
    {
        g.setColour (juce::Colour (0xff9a9ca0));
        g.setFont (uiFont (10.0f));
        g.drawFittedText ("Ctrl+clique soma\nvários racks"_t, 10, 372, leftW - 20, 28, juce::Justification::centred, 2);
    }
}

void OverviewPage::resized()
{
    const int bx = 10, bw = leftW - 20, bh = 62;
    racksBtn.setBounds (bx, 34, bw, 46);
    automixBtn.setBounds (bx, 86, bw, 25);
    duckerBtn.setBounds (bx, 113, bw, 25);
    soloModeBtn.setBounds (bx, 140, bw, 25);
    antiBtn.setBounds (bx, 167, bw, 25);
    bandModeBtn.setBounds (bx, 194, bw, 25);

    // painel do modo (y 222 .. 428)
    automixEnable.setBounds (bx, 224, bw, 32);
    amReset.setBounds (bx, 262, bw, 26);
    dkOn.setBounds (bx, 224, bw, 30);
    dkDepth.setBounds (bx, 258, bw, 24);
    dkThresh.setBounds (bx, 286, bw, 24);
    dkRelease.setBounds (bx, 314, bw, 24);
    dkHold.setBounds (bx, 342, bw, 24);
    duckMeter->setBounds (bx, 372, bw, 52);
    soloClear.setBounds (bx, 224, bw, 30);
    soloOutBtn.setBounds (bx, 258, bw, 24);
    soloPflBtn.setBounds (bx, 286, bw, 24);
    soloLevelBtn.setBounds (bx, 314, bw, 24);
    soloMeter.setBounds (bx, 346, bw, 12);
    afbSens.setBounds (bx, 224, bw, 24);
    afbMax.setBounds (bx, 252, bw, 24);
    afbAllOff.setBounds (bx, 284, bw, 26);
    afbClearAll.setBounds (bx, 316, bw, 26);
    bandOnBtn.setBounds (bx, 224, bw, 34);
    bandLearnBtn.setBounds (bx, 264, bw, 42);
    bandClearBtn.setBounds (bx, 312, bw, 24);
    // em telas mais altas (Mac 16:10) os botões de LAYERS acompanham a base
    const int dy = juce::jmax (0, getHeight() - 945);
    layerBtns[4]->setBounds (bx, 436 + dy, bw, bh);      // ALL
    layerBtns[5]->setBounds (bx, 552 + dy, bw, bh);      // CUSTOM
    for (int i = 0; i < 4; ++i)
        layerBtns[i]->setBounds (bx, 630 + dy + i * 78, bw, bh);

    auto area = getLocalBounds().withTrimmedLeft (leftW + 2);
    const float colW = (float) area.getWidth() / 16.0f;
    for (int i = 0; i < 16; ++i)
    {
        const int x0 = area.getX() + juce::roundToInt (i * colW), x1 = area.getX() + juce::roundToInt ((i + 1) * colW);
        strips[i]->setBounds (x0, 0, x1 - x0 - 2, area.getHeight());
    }
    const float rowH = (float) area.getHeight() / 4.0f;
    for (int i = 0; i < maxRacks; ++i)
        compact[i]->setBounds (area.getX() + juce::roundToInt ((i % 16) * colW), juce::roundToInt ((i / 16) * rowH),
                               juce::roundToInt (colW) - 3, juce::roundToInt (rowH) - 4);
}

//==============================================================================
/** Editor de página personalizada: 16 posições, cada uma com o rack escolhido. */
class CustomPageEditor : public juce::Component
{
public:
    CustomPageEditor (Show& s, int p, std::function<void()> changed) : show (s), page (p), onChanged (std::move (changed))
    {
        for (int i = 0; i < 16; ++i)
        {
            auto* cb = boxes.add (new juce::ComboBox());
            cb->addItem ("(vazio)", 1);
            for (int r = 0; r < maxRacks; ++r)
                cb->addItem (juce::String (r + 1) + "  " + show.engine.getRack (r).name, r + 2);
            cb->setSelectedId (show.customPages[(size_t) page][(size_t) i] + 2, juce::dontSendNotification);
            cb->onChange = [this, i, cb]
            {
                show.customPages[(size_t) page][(size_t) i] = cb->getSelectedId() - 2;
                show.markDirty();
                if (onChanged) onChanged();
            };
            addAndMakeVisible (cb);
        }
        setSize (460, 16 * 30 + 40);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Colours::text);
        g.setFont (uiFont (15.0f, true));
        g.drawText ("PAGE " + juce::String (page + 1) + " - escolha o rack de cada posição"_t, 10, 6, getWidth() - 20, 24, juce::Justification::centredLeft);
        g.setFont (uiFont (13.0f));
        for (int i = 0; i < 16; ++i)
            g.drawText (juce::String (i + 1), 10, 36 + i * 30, 30, 26, juce::Justification::centredLeft);
    }
    void resized() override
    {
        for (int i = 0; i < 16; ++i) boxes[i]->setBounds (44, 36 + i * 30, getWidth() - 54, 26);
    }
private:
    Show& show;
    int page;
    std::function<void()> onChanged;
    juce::OwnedArray<juce::ComboBox> boxes;
};

void OverviewPage::editCustomPage (int page)
{
    juce::PopupMenu m;
    m.addSectionHeader ("PAGE " + juce::String (page + 1));
    m.addItem (1, "Escolher racks de cada posição..."_t);
    for (int l = 0; l < 4; ++l)
        m.addItem (10 + l, "Preencher com racks " + juce::String (l * 16 + 1) + "-" + juce::String (l * 16 + 16));
    m.addItem (20, "Preencher com racks usados"_t);
    m.addItem (21, "Limpar página"_t);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (layerBtns[5]),
        [this, page] (int r)
        {
            auto& p = host.show.customPages[(size_t) page];
            if (r == 1)
            {
                auto editor = std::make_unique<CustomPageEditor> (host.show, page, [this] { updateLayout(); });
                juce::CallOutBox::launchAsynchronously (std::move (editor), layerBtns[5]->getScreenBounds(), nullptr);
                return;
            }
            if (r >= 10 && r < 14) for (int i = 0; i < 16; ++i) p[(size_t) i] = (r - 10) * 16 + i;
            else if (r == 20)
            {
                p.fill (-1);
                int n = 0;
                for (int i = 0; i < maxRacks && n < 16; ++i)
                    if (host.engine.getRack (i).used.load()) p[(size_t) n++] = i;
            }
            else if (r == 21) p.fill (-1);
            else return;
            host.show.markDirty();
            customPage = page;
            layer = 5 + page;
            updateLayout();
        });
}

} // namespace mav
