// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "RackPage.h"
#include "PluginThumbs.h"
#include "RackCopy.h"

namespace mav
{

namespace RP
{
    const juce::Colour panelBg   { 0xff1c1d1f };
    const juce::Colour panelEdge { 0xff2e3033 };
    const juce::Colour boxBg     { 0xff0b0b0c };
    const juce::Colour boxEdge   { 0xff9a9ca0 };
    const juce::Colour label     { 0xffc9cbcf };
    const juce::Colour blueBg    { 0xff0c2a3e };
}

static juce::File presetFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
   #if JUCE_MAC
                 .getChildFile ("Application Support")
   #endif
                 .getChildFile ("MixAoVivo").getChildFile ("Rack Presets");
    f.createDirectory();
    return f;
}

void showRackPresetMenu (UIHost& host, juce::Component* anchor)
{
    static std::unique_ptr<juce::FileChooser> chooser;
    const int rack = host.selectedRack;
    auto& r = host.engine.getRack (rack);

    juce::PopupMenu m, colours, copy, recent;
    m.addSectionHeader ("PRESET  -  " + r.name);
    m.addItem (1, "Carregar preset...", ! host.isLocked());
    m.addItem (2, "Salvar preset...");
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.mavrack");
    files.sort();
    for (int i = 0; i < juce::jmin (40, files.size()); ++i)
        recent.addItem (1000 + i, files[i].getFileNameWithoutExtension());
    m.addSubMenu ("Presets salvos", recent, ! files.isEmpty() && ! host.isLocked());
    m.addSeparator();
    m.addItem (3, "Renomear rack...", ! host.isLocked());
    for (int i = 0; i < 12; ++i) colours.addColouredItem (100 + i, "Cor " + juce::String (i + 1), rackPalette (i), true, r.colour == rackPalette (i));
    m.addSubMenu ("Cor do rack", colours, ! host.isLocked());
    for (int i = 0; i < maxRacks; ++i)
        if (i != rack) copy.addItem (200 + i, juce::String (i + 1) + "  " + host.engine.getRack (i).name);
    m.addSubMenu ("Copiar este rack para", copy, ! host.isLocked());
    RackCopy::addMenuItems (m, host, rack, 900);
    m.addItem (4, "Limpar rack", ! host.isLocked());

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [&host, rack, files] (int res)
    {
        auto& R = host.engine.getRack (rack);
        if (RackCopy::handleMenuResult (host, rack, res, 900)) return;
        if (res == 1)
        {
            chooser = std::make_unique<juce::FileChooser> ("Carregar preset de rack", presetFolder(), "*.mavrack");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [&host, rack] (const juce::FileChooser& fc)
                {
                    auto f = fc.getResult();
                    if (f.existsAsFile() && ! host.show.loadRackPreset (rack, f))
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset", "Não foi possível abrir o preset."_t);
                });
        }
        else if (res == 2)
        {
            chooser = std::make_unique<juce::FileChooser> ("Salvar preset de rack", presetFolder().getChildFile (R.name + ".mavrack"), "*.mavrack");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                [&host, rack] (const juce::FileChooser& fc)
                {
                    auto f = fc.getResult();
                    if (f != juce::File()) host.show.saveRackPreset (rack, f.withFileExtension ("mavrack"));
                });
        }
        else if (res == 3)
            askText ("Rack " + juce::String (rack + 1), "Nome do rack:", R.name,
                     [&host, rack] (const juce::String& n) { if (n.isNotEmpty()) host.show.setRackName (rack, n); });
        else if (res == 4)
            confirm ("Limpar rack", "Remover todos os plugins e a configuração do rack "_t + juce::String (rack + 1) + "?",
                     [&host, rack] { host.engine.clearRack (rack); host.engine.clearLiveTools (rack); host.show.touch(); });
        else if (res >= 100 && res < 112) host.show.setRackColour (rack, rackPalette (res - 100));
        else if (res >= 200 && res < 200 + maxRacks) host.show.copyRack (rack, res - 200);
        else if (res >= 1000 && res - 1000 < files.size()) host.show.loadRackPreset (rack, files[res - 1000]);
    });
}

//==============================================================================
float ScaleMeter::dbToY (float db, float top, float bottom)
{
    // escala igual à do rack: 0, -10, -15, -20, -25, -30, -40, -60, -inf
    static const float dbs[]  = { 0.0f, -10.0f, -15.0f, -20.0f, -25.0f, -30.0f, -40.0f, -60.0f, -100.0f };
    static const float pos[]  = { 0.0f, 0.096f, 0.242f, 0.388f, 0.534f, 0.681f, 0.827f, 0.914f, 1.0f };
    if (db >= 0.0f) return top;
    for (int i = 1; i < 9; ++i)
        if (db >= dbs[i])
        {
            const float t = (db - dbs[i - 1]) / (dbs[i] - dbs[i - 1]);
            return top + (bottom - top) * (pos[i - 1] + t * (pos[i] - pos[i - 1]));
        }
    return bottom;
}

void ScaleMeter::tick()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float pk = sources[c] != nullptr ? sources[c]->exchange (0.0f, std::memory_order_relaxed) : 0.0f;
        const float db = juce::Decibels::gainToDecibels (pk, -100.0f);
        level[c] = db > level[c] ? db : juce::jmax (-100.0f, level[c] - 1.5f);
        if (std::abs (level[c] - shown[c]) > 0.2f) { shown[c] = level[c]; changed = true; }
    }
    if (changed) repaint();
}

void ScaleMeter::paint (juce::Graphics& g)
{
    const float top = 6.0f, bottom = (float) getHeight() - 6.0f;
    const juce::String labels[] = { "0", "-10", "-15", "-20", "-25", "-30", "-40", "-60", "-∞"_t };
    const float dbs[] = { 0.0f, -10.0f, -15.0f, -20.0f, -25.0f, -30.0f, -40.0f, -60.0f, -100.0f };
    g.setFont (uiFont (fontSize));
    const float lw = labelW > 0.0f ? labelW : 40.0f;
    for (int i = 0; i < 9; ++i)
    {
        const float y = dbToY (dbs[i], top, bottom);
        g.setColour (RP::label.withAlpha (0.8f));
        g.drawText (labels[i] + juce::String::fromUTF8 (" \xe2\x80\x93"), juce::Rectangle<float> (0.0f, y - 7.0f, lw, 14.0f), juce::Justification::centredRight);
    }

    const float bx = labelW > 0.0f ? labelW + 3.0f : (float) getWidth() * 0.5f + 8.0f;
    for (int c = 0; c < 2; ++c)
    {
        juce::Rectangle<float> bar (bx + c * (barW + 2.0f), top, barW, bottom - top);
        g.setColour (juce::Colour (0xff2a2b2e));
        g.fillRoundedRectangle (bar, 2.0f);
        const float y = dbToY (shown[c], top, bottom);
        if (y < bottom - 0.5f)
        {
            juce::ColourGradient grad (Colours::meterHigh, 0, top, Colours::meterLow, 0, bottom, false);
            grad.addColour (0.1, Colours::meterMid);
            grad.addColour (0.25, Colours::meterLow);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (bar.withTop (y), 2.0f);
        }
    }
    if (clip != nullptr && clip->load())
    {
        g.setColour (Colours::meterHigh);
        g.fillRect (bx, 0.0f, 12.0f, 4.0f);
    }
}

//==============================================================================
void GainKnob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float radius = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const float startA = -juce::MathConstants<float>::pi * 0.75f, endA = juce::MathConstants<float>::pi * 0.75f;

    // marcas em volta
    g.setColour (RP::label.withAlpha (0.65f));
    for (int i = 0; i <= 30; ++i)
    {
        const float a = startA + (endA - startA) * (float) i / 30.0f;
        const float r1 = radius * (i % 5 == 0 ? 0.80f : 0.84f), r2 = radius * 0.92f;
        g.drawLine (c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, c.x + std::sin (a) * r2, c.y - std::cos (a) * r2, i % 5 == 0 ? 1.4f : 0.9f);
    }
    g.setFont (uiFont (10.0f));
    g.drawText ("0", juce::Rectangle<float> (c.x - 10, b.getY() - 2, 20, 10), juce::Justification::centred);

    // corpo
    const float kr = radius * 0.70f;
    juce::ColourGradient body (juce::Colour (0xff3a3c40), c.x, c.y - kr, juce::Colour (0xff050506), c.x, c.y + kr, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (juce::Colour (0xff111214));
    g.fillEllipse (c.x - kr * 0.86f, c.y - kr * 0.86f, kr * 1.72f, kr * 1.72f);

    // ponteiro
    const float norm = (value - minV) / (maxV - minV);
    const float a = startA + (endA - startA) * norm;
    g.setColour (juce::Colours::white);
    g.drawLine (c.x + std::sin (a) * kr * 0.25f, c.y - std::cos (a) * kr * 0.25f,
                c.x + std::sin (a) * kr * 0.80f, c.y - std::cos (a) * kr * 0.80f, 3.0f);
}

void GainKnob::set (float v)
{
    v = juce::jlimit (minV, maxV, std::round (v * 10.0f) / 10.0f);
    if (v != value) { value = v; repaint(); if (onChange) onChange (v); }
}

void GainKnob::mouseDrag (const juce::MouseEvent& e)
{
    const float sens = e.mods.isCommandDown() || e.mods.isShiftDown() ? 1000.0f : 220.0f;
    set (start + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * (maxV - minV) / sens);
}

void GainKnob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    set (value + (w.deltaY > 0 ? 0.5f : -0.5f));
}

//==============================================================================
juce::Rectangle<float> TouchFader::track() const
{
    auto b = getLocalBounds().toFloat();
    return b.withSizeKeepingCentre (8.0f, b.getHeight() - 70.0f);
}

void TouchFader::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto t = track();
    g.setColour (RP::label.withAlpha (0.35f));
    for (int i = 0; i <= 32; ++i)
    {
        const float y = t.getY() + t.getHeight() * (float) i / 32.0f;
        g.drawHorizontalLine ((int) y, b.getCentreX() - 26.0f, b.getCentreX() - 18.0f);
        g.drawHorizontalLine ((int) y, b.getCentreX() + 18.0f, b.getCentreX() + 26.0f);
    }
    g.setColour (juce::Colour (0xff050506));
    g.fillRoundedRectangle (t, 4.0f);
    g.setColour (juce::Colour (0xff3a3c40));
    g.drawRoundedRectangle (t, 4.0f, 1.0f);

    const float y = t.getBottom() - value * t.getHeight();
    juce::Rectangle<float> cap (b.getCentreX() - 17.0f, y - 30.0f, 34.0f, 60.0f);
    juce::ColourGradient grad (juce::Colour (0xff4a4c51), 0, cap.getY(), juce::Colour (0xff1c1d20), 0, cap.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (juce::Colour (0xff6a6d73));
    g.drawRoundedRectangle (cap, 3.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 6.0f, 2.0f));
}

void TouchFader::mouseDown (const juce::MouseEvent& e)
{
    start = value;
    if (onGesture) onGesture (true);
    auto t = track();
    const float capY = t.getBottom() - value * t.getHeight();
    if (std::abs ((float) e.y - capY) > 30.0f) // clique fora da capa: pula para a posição
    {
        value = juce::jlimit (0.0f, 1.0f, (t.getBottom() - (float) e.y) / t.getHeight());
        start = value;
        repaint();
        if (onChange) onChange (value);
    }
}

void TouchFader::mouseDrag (const juce::MouseEvent& e)
{
    const float sens = e.mods.isCommandDown() || e.mods.isShiftDown() ? 4.0f : 1.0f;
    value = juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / (track().getHeight() * sens));
    repaint();
    if (onChange) onChange (value);
}

//==============================================================================
class RackPage::SlotBox : public juce::Component
{
public:
    SlotBox (UIHost& h, RackPage& p, int i) : host (h), page (p), index (i) {}

    juce::Rectangle<float> headerR() const { return getLocalBounds().toFloat().reduced (2.0f).withHeight (30.0f); }
    juce::Rectangle<float> inR() const     { auto b = getLocalBounds().toFloat().reduced (2.0f); return { b.getX() + 6, b.getY() + 36, 34, b.getHeight() - 36 - 30 }; }
    juce::Rectangle<float> footR() const   { auto b = getLocalBounds().toFloat().reduced (2.0f); return b.withTop (b.getBottom() - 22.0f); }
    juce::Rectangle<float> footCell (int c) const
    {
        auto f = footR();
        const float w[] = { 0.40f, 0.15f, 0.30f, 0.15f };
        float x = f.getX();
        for (int i = 0; i < c; ++i) x += f.getWidth() * w[i];
        return { x, f.getY(), f.getWidth() * w[c], f.getHeight() };
    }

    static void chevron (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        auto cr = r.withSizeKeepingCentre (12.0f, 7.0f);
        juce::Path p;
        p.startNewSubPath (cr.getX(), cr.getY()); p.lineTo (cr.getCentreX(), cr.getBottom()); p.lineTo (cr.getRight(), cr.getY());
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        auto* s = host.engine.getSlot (host.selectedRack, index);
        const bool sel = host.selectedSlot == index && s != nullptr;
        g.setColour (RP::boxBg);
        g.fillRect (b);

        if (s == nullptr)
        {
            g.setColour (RP::boxEdge);
            g.drawRect (b, 1.0f);
            auto header = b.removeFromTop (36.0f).reduced (10.0f, 0.0f);
            chevron (g, header.removeFromRight (18.0f), RP::label);
            g.setColour (RP::label);
            g.setFont (uiFont (17.0f));
            g.drawText ("ADD PLUGIN", header, juce::Justification::centredLeft);
            return;
        }

        const bool byp = s->bypassed.load();
        const bool rackOn = host.engine.getRack (host.selectedRack).on.load();

        // barra do nome
        auto hr = headerR();
        g.setColour (juce::Colour (0xff3a3b3e));
        g.fillRect (hr);
        chevron (g, hr.removeFromRight (30.0f), RP::label);
        g.setColour (juce::Colours::white);
        g.setFont (uiFont (16.0f));
        g.drawFittedText (s->getName(), hr.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);

        // IN (ativo/bypass)
        auto ir = inR();
        const bool active = ! byp && rackOn;
        g.setColour (active ? RP::blueBg : juce::Colour (0xff0d0d0e));
        g.fillRect (ir);
        g.setColour (active ? Colours::accent : juce::Colour (0xff55585e));
        g.drawRect (ir, 1.2f);
        g.setFont (uiFont (14.0f));
        g.drawText ("IN", ir, juce::Justification::centred);

        // divisória + miniatura (foto do plugin, como no SuperRack; sem foto ainda, mostra o formato)
        g.setColour (juce::Colour (0xff55585e));
        g.drawVerticalLine ((int) ir.getRight() + 10, ir.getY(), ir.getBottom());
        auto thumb = juce::Rectangle<float> (ir.getRight() + 20, ir.getY(), b.getRight() - ir.getRight() - 26, ir.getHeight()).reduced (2.0f);
        if (auto img = PluginThumbs::get().find (s->description); img.isValid())
        {
            const auto place = juce::RectanglePlacement (juce::RectanglePlacement::xRight | juce::RectanglePlacement::yMid);
            const auto dest = place.appliedTo (img.getBounds().toFloat(), thumb);
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.setOpacity (byp || ! rackOn ? 0.35f : 1.0f);
            g.drawImage (img, dest);
            g.setOpacity (1.0f);
            g.setColour (juce::Colour (0xff2c2e31));
            g.drawRect (dest, 1.0f);
        }
        else
        {
            const auto fmt = s->description.pluginFormatName;
            g.setColour (byp ? Colours::textDim : juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (thumb.getHeight() * 0.62f, juce::Font::bold | juce::Font::italic)));
            g.drawFittedText (fmt == "VST3" ? juce::String ("VST3") : fmt == "AudioUnit" ? juce::String ("AU") : fmt,
                              thumb.toNearestInt(), juce::Justification::centredRight, 1, 0.6f);
        }

        // rodapé: LT | SC | SAFE | H
        g.setFont (uiFont (11.0f));
        const juce::uint16 safeBit = (juce::uint16) (1u << (ScopeItem::Plugin1 + index));
        const bool safe = (host.show.recallSafe[(size_t) host.selectedRack] & safeBit) != 0;
        bool hot = false;
        for (auto& hp : host.show.hotPlugins) hot = hot || (hp.rack == host.selectedRack && hp.slot == index);
        const bool sc = s->instance != nullptr && s->instance->getBusCount (true) > 1;
        const int lat = s->latency.load();
        const juce::String texts[] = { "LT  " + juce::String (juce::roundToInt (lat * 1000.0 / juce::jmax (1.0, host.engine.getSampleRate()))) + "ms",
                                       "SC", "SAFE", "H" };
        const bool on[] = { false, sc, safe, hot };
        const juce::Colour onCols[] = { RP::label, Colours::accent, Colours::safe, Colours::on };
        for (int c = 0; c < 4; ++c)
        {
            auto cell = footCell (c);
            g.setColour (on[c] ? onCols[c].withAlpha (0.25f) : juce::Colour (0xff101112));
            g.fillRect (cell.reduced (0.5f));
            g.setColour (juce::Colour (0xff2c2e31));
            g.drawRect (cell, 1.0f);
            g.setColour (c == 0 ? RP::label : (on[c] ? onCols[c] : juce::Colour (0xff4a4c50)));
            g.drawText (texts[c], cell.reduced (4.0f, 0.0f), c == 0 ? juce::Justification::centredLeft : juce::Justification::centred);
        }

        g.setColour (sel ? juce::Colour (0xffe8d23a) : RP::boxEdge.withAlpha (0.6f));
        g.drawRect (b, sel ? 2.0f : 1.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* s = host.engine.getSlot (host.selectedRack, index);
        const auto pos = e.position;
        if (s == nullptr || e.mods.isPopupMenu() || (headerR().contains (pos) && pos.x > getWidth() - 34))
        {
            if (! host.isLocked()) host.pluginMenu (host.selectedRack, index, this);
            return;
        }
        if (inR().contains (pos) || e.mods.isAltDown() || e.mods.isShiftDown())
        {
            if (! host.isLocked()) host.show.setBypass (host.selectedRack, index, ! s->bypassed.load());
            return;
        }
        if (footCell (2).contains (pos)) // SAFE: recall safe deste plugin
        {
            if (host.isLocked()) return;
            host.show.recallSafe[(size_t) host.selectedRack] ^= (juce::uint16) (1u << (ScopeItem::Plugin1 + index));
            host.show.markDirty();
            return;
        }
        if (footCell (3).contains (pos)) // H: hot plugin
        {
            if (host.isLocked()) return;
            auto& hots = host.show.hotPlugins;
            bool removed = false;
            for (auto& hp : hots) if (hp.rack == host.selectedRack && hp.slot == index) { hp = {}; removed = true; }
            if (! removed)
                for (auto& hp : hots) if (! hp.isSet()) { hp = { host.selectedRack, index }; break; }
            host.show.markDirty();
            return;
        }
        page.selectSlot (index);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (host.engine.getSlot (host.selectedRack, index) != nullptr && headerR().contains (e.position))
            host.togglePlugin (host.selectedRack, index); // janela solta
    }

private:
    UIHost& host;
    RackPage& page;
    const int index;
};

//==============================================================================
static void styleSelector (Btn& b)
{
    b.offColour = RP::boxBg;
    b.border = juce::Colour (0xff3a3c40);
    b.chevron = true;
    b.bold = false;
    b.fontSize = 15.0f;
    b.just = juce::Justification::centredLeft;
}

static void styleAB (Btn& b)
{
    b.offColour = juce::Colour (0xff070708);
    b.onColour = RP::blueBg;
    b.border = juce::Colour (0xff55585e);
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.bold = false;
    b.fontSize = 18.0f;
    b.corner = 1.0f;
}

RackPage::~RackPage() = default;

RackPage::RackPage (UIHost& h) : host (h)
{
    for (auto* c : std::initializer_list<juce::Component*> { &inSel, &inA, &inB, &onBtn, &inMeter, &inValue, &inKnob,
                                                             &windowBtn, &paramPill, &fader,
                                                             &outSel, &automixBtn, &outA, &outB, &muteBtn, &outMeter, &outValue, &outKnob })
        addAndMakeVisible (c);
    for (int i = 0; i < slotsPerRack; ++i)
        addAndMakeVisible (slots.add (new SlotBox (host, *this, i)));

    auto R = [this]() -> Rack& { return host.engine.getRack (host.selectedRack); };
    auto locked = [this] { return host.isLocked(); };

    // ---- INPUT ----
    styleSelector (inSel);
    styleSelector (outSel);
    styleAB (inA); styleAB (inB); styleAB (outA); styleAB (outB);
    inSel.onClick = [this, R, locked] { if (! locked()) host.ioMenu (host.selectedRack, true, R().useInB.load(), &inSel); };
    auto setInB = [this, R, locked] (bool b)
    {
        if (locked() || R().useInB.load() == b) return;
        const int before = R().numChannels();
        R().useInB = b;
        if (R().numChannels() != before) host.engine.refreshRackChannels (host.selectedRack);
        host.show.markDirty();
    };
    inA.onClick = [setInB] { setInB (false); };
    inB.onClick = [setInB] { setInB (true); };

    onBtn.offColour = juce::Colour (0xff070708);
    onBtn.onColour = juce::Colour (0xff0f3d14);
    onBtn.border = juce::Colour (0xff55585e);
    onBtn.onBorder = Colours::on.darker (0.3f);
    onBtn.onText = Colours::on;
    onBtn.bold = false;
    onBtn.fontSize = 18.0f;
    onBtn.corner = 1.0f;
    onBtn.onClick = [this, R, locked] { if (! locked()) host.show.setOn (host.selectedRack, ! R().on.load()); };

    for (auto* v : { &inValue, &outValue }) { v->pill = true; v->minV = -60.0f; v->maxV = 24.0f; }
    inValue.onChange = [this, locked] (float v) { if (! locked()) host.show.setInGain (host.selectedRack, v); };
    outValue.onChange = [this, locked] (float v) { if (! locked()) host.show.setOutGain (host.selectedRack, v); };
    inKnob.onChange = [this, locked] (float v) { if (! locked()) host.show.setInGain (host.selectedRack, v); };
    outKnob.onChange = [this, locked] (float v) { if (! locked()) host.show.setOutGain (host.selectedRack, v); };

    // ---- ícone "janela solta" no canto da área do plugin ----
    windowBtn.offColour = juce::Colours::transparentBlack;
    windowBtn.fontSize = 18.0f;
    windowBtn.bold = false;
    windowBtn.textColour = juce::Colour (0xff8a8d93);
    windowBtn.setTooltip ("Abrir o plugin numa janela separada / trazer de volta");
    windowBtn.onClick = [this] { if (host.engine.getSlot (host.selectedRack, host.selectedSlot)) host.togglePlugin (host.selectedRack, host.selectedSlot); };

    // ---- TOUCH AND SLIDE ----
    paramPill.offColour = juce::Colour (0xff111213);
    paramPill.border = juce::Colour (0xff3a3c40);
    paramPill.corner = 15.0f;
    paramPill.bold = false;
    paramPill.fontSize = 12.0f;
    paramPill.onClick = [this]
    {
        auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot);
        if (s == nullptr) return;
        juce::PopupMenu m;
        m.addSectionHeader ("Parâmetro do Touch and Slide"_t);
        const auto& ps = s->instance->getParameters();
        for (int i = 0; i < juce::jmin (300, ps.size()); ++i)
            m.addItem (i + 1, ps[i]->getName (60), true, i == faderParam);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&paramPill),
                         [this] (int r) { if (r > 0) { faderParam = r - 1; tick(); } });
    };
    fader.onGesture = [this] (bool begin)
    {
        if (auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot))
            if (auto* p = s->instance->getParameters()[faderParam])
            { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
    };
    fader.onChange = [this] (float v)
    {
        if (auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot))
            if (auto* p = s->instance->getParameters()[faderParam])
                p->setValueNotifyingHost (v);
    };

    // ---- OUTPUT ----
    outSel.onClick = [this, locked] { if (! locked()) host.ioMenu (host.selectedRack, false, editingOutB, &outSel); };
    outA.onClick = [this] { editingOutB = false; refresh(); };
    outB.onClick = [this] { editingOutB = true; refresh(); };
    outB.onRightClick = [this, R, locked] (const juce::MouseEvent&) { if (! locked()) { R().outBOn = ! R().outBOn.load(); host.show.markDirty(); } };

    automixBtn.offColour = juce::Colour (0xff101112);
    automixBtn.textColour = juce::Colour (0xff4a4c50);
    automixBtn.onColour = juce::Colour (0xff2c1f40);
    automixBtn.onText = juce::Colour (0xffc9a8ff);
    automixBtn.bold = false;
    automixBtn.fontSize = 13.0f;
    automixBtn.onClick = [this, R, locked]
    {
        if (! locked()) host.show.setAutomix (host.selectedRack, ! R().automixOn.load(), R().automixMode.load(), R().automixWeightDb.load());
    };
    automixBtn.onRightClick = [this, R, locked] (const juce::MouseEvent&)
    {
        if (locked()) return;
        juce::PopupMenu m, w;
        m.addSectionHeader ("AUTOMIX");
        m.addItem (1, "Automix ligado", true, R().automixOn.load());
        m.addItem (2, "AUTO", true, R().automixMode.load() == 0);
        m.addItem (3, "MANUAL", true, R().automixMode.load() == 1);
        m.addItem (4, "MUTE", true, R().automixMode.load() == 2);
        for (int d = -15; d <= 15; d += 3) w.addItem (100 + d + 15, juce::String (d) + " dB", true, juce::roundToInt (R().automixWeightDb.load()) == d);
        m.addSubMenu ("Weight", w);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&automixBtn), [this, R] (int r)
        {
            bool on = R().automixOn.load(); int mode = R().automixMode.load(); float wt = R().automixWeightDb.load();
            if (r == 1) on = ! on; else if (r >= 2 && r <= 4) { mode = r - 2; on = true; } else if (r >= 100) wt = (float) (r - 115); else return;
            host.show.setAutomix (host.selectedRack, on, mode, wt);
        });
    };

    muteBtn.offColour = juce::Colour (0xff070708);
    muteBtn.onColour = juce::Colour (0xff4a0d10);
    muteBtn.border = juce::Colour (0xff55585e);
    muteBtn.onBorder = Colours::mute;
    muteBtn.onText = juce::Colour (0xffff6b6f);
    muteBtn.bold = false;
    muteBtn.fontSize = 18.0f;
    muteBtn.corner = 1.0f;
    muteBtn.onClick = [this, R, locked] { if (! locked()) host.show.setMute (host.selectedRack, ! R().mute.load()); };
}

void RackPage::selectSlot (int slot)
{
    host.selectedSlot = slot;
    faderParam = -1;
    host.refreshAll();
}

void RackPage::refresh()
{
    auto& r = host.engine.getRack (host.selectedRack);
    const auto inNames = host.engine.getInputNames();
    const auto outNames = host.engine.getOutputNames();
    auto ioName = [] (IOSel s, const juce::StringArray& names)
    {
        if (! s.isValid()) return juce::String();
        auto n = names[s.channel];
        if (s.stereo) n += " / " + names[s.channel + 1];
        return n;
    };

    const bool b = r.useInB.load();
    const auto in = b ? r.getInB() : r.getInA();
    inSel.setButtonText (in.isValid() ? (in.stereo ? "In " : "In ") + in.toString() : juce::String());
    inSel.setTooltip (ioName (in, inNames));
    inA.setOn (! b); inB.setOn (b);
    onBtn.setOn (r.on.load());
    inValue.setValue (r.inGainDb.load());
    inKnob.setValue (r.inGainDb.load());

    const auto out = editingOutB ? r.getOutB() : r.getOutA();
    outSel.setButtonText (out.isValid() ? "Out " + out.toString() : juce::String());
    outSel.setTooltip (ioName (out, outNames));
    outA.setOn (! editingOutB);
    outB.setOn (editingOutB);
    outB.setButtonText (r.outBOn.load() && r.getOutB().isValid() ? juce::String::fromUTF8 ("B \xe2\x80\xa2") : juce::String ("B"));
    outB.setTooltip ("Clique: editar a saída B.  Clique direito: liga/desliga a saída B."_t);
    automixBtn.setOn (r.automixOn.load());
    automixBtn.setButtonText (r.automixOn.load() ? juce::String ("Automix ") + (r.automixMode.load() == 0 ? "AUTO" : r.automixMode.load() == 1 ? "MAN" : "MUTE")
                                                 : juce::String ("Automix"));
    muteBtn.setOn (r.mute.load());
    outValue.setValue (r.outGainDb.load());
    outKnob.setValue (r.outGainDb.load());

    const double sr = juce::jmax (1.0, host.engine.getSampleRate());
    const int total = host.engine.getRackLatency (host.selectedRack) + r.delaySamples.load();
    latencyText = "-" + juce::String (total * 1000.0 / sr, total > 0 ? 1 : 0) + "ms";

    inMeter.sources[0] = &r.inPeak[0];  inMeter.sources[1] = &r.inPeak[1];  inMeter.clip = &r.clipIn;
    outMeter.sources[0] = &r.outPeak[0]; outMeter.sources[1] = &r.outPeak[1]; outMeter.clip = &r.clipOut;

    auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot);
    windowBtn.setVisible (s != nullptr);
    windowBtn.setButtonText (juce::String::fromUTF8 (s != nullptr && host.isPluginOpen (host.selectedRack, host.selectedSlot) ? "\xe2\x96\xa3" : "\xe2\xa7\x89"));

    for (auto* sb : slots) sb->repaint();
    tick();
    repaint();
}

void RackPage::tick()
{
    inMeter.tick();
    outMeter.tick();

    auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot);
    auto* inst = s != nullptr ? s->instance.get() : nullptr;
    if (inst != faderPlugin) { faderPlugin = inst; faderParam = -1; }
    if (inst == nullptr)
    {
        paramPill.setButtonText ({});
        fader.setEnabled (false);
        return;
    }
    fader.setEnabled (true);
    const int touched = s->lastTouched.load();
    const auto& ps = inst->getParameters();
    if (touched >= 0 && touched < ps.size() && ! fader.isMouseButtonDown()) faderParam = touched;
    if (faderParam < 0 || faderParam >= ps.size()) faderParam = ps.isEmpty() ? -1 : 0;
    if (faderParam < 0) { paramPill.setButtonText ("---"); return; }

    auto* p = ps[faderParam];
    const auto label = p->getName (24) + "  " + p->getCurrentValueAsText();
    if (paramPill.getButtonText() != label) paramPill.setButtonText (label);
    const float v = p->getValue();
    if (! fader.isMouseButtonDown() && std::abs (v - fader.value) > 0.001f) { fader.value = v; fader.repaint(); }
}

void RackPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0d0d0e));

    for (auto r : { inputPanel, outputPanel })
    {
        g.setColour (RP::panelBg);
        g.fillRect (r);
        g.setColour (RP::panelEdge);
        g.drawRect (r, 1);
    }
    g.setColour (juce::Colour (0xff141516));
    g.fillRect (slotsPanel);

    // área do plugin
    juce::ColourGradient eg (juce::Colour (0xff1f2022), 0, (float) editorPanel.getY(), juce::Colour (0xff111112), 0, (float) editorPanel.getBottom(), false);
    g.setGradientFill (eg);
    g.fillRect (editorPanel);
    auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot);
    if (s == nullptr || host.isPluginOpen (host.selectedRack, host.selectedSlot))
    {
        g.setColour (Colours::textDim.withAlpha (0.5f));
        g.setFont (uiFont (16.0f));
        g.drawText (s == nullptr ? "Clique em ADD PLUGIN para inserir um plugin" : "O plugin está aberto numa janela separada (o ícone no canto traz de volta)"_t,
                    editorBody, juce::Justification::centred);
    }

    // TOUCH AND SLIDE
    auto tp = touchPanel;
    juce::ColourGradient tg (juce::Colour (0xff1e1f21), (float) tp.getX(), 0, juce::Colour (0xff161718), (float) tp.getRight(), 0, false);
    g.setGradientFill (tg);
    g.fillRect (tp);
    g.setColour (RP::label);
    g.setFont (uiFont (16.0f));
    g.drawFittedText ("TOUCH\nAND\nSLIDE", tp.getX(), 36, tp.getWidth(), 66, juce::Justification::centred, 3);

    // títulos
    g.setFont (uiFont (16.0f));
    g.drawText ("INPUT", inputPanel.withHeight (34), juce::Justification::centred);
    g.drawText ("OUTPUT", outputPanel.withHeight (34), juce::Justification::centred);

    // nomes dos canais e latência
    g.setColour (RP::boxBg);
    g.fillRect (inSel.getBounds().withY (inSel.getBottom()).withHeight (30));
    g.fillRect (outSel.getBounds().withY (outSel.getBottom()).withHeight (30));
    g.fillRect (outputPanel.getX() + 10, 112, outputPanel.getWidth() - 20, 64);
    g.setColour (RP::label);
    g.setFont (uiFont (12.0f));
    g.drawFittedText (inSel.getTooltip(), inSel.getBounds().withY (inSel.getBottom()).withHeight (30).reduced (6, 0), juce::Justification::centredLeft, 1, 0.7f);
    g.drawFittedText (outSel.getTooltip(), outSel.getBounds().withY (outSel.getBottom()).withHeight (30).reduced (6, 0), juce::Justification::centredLeft, 1, 0.7f);
    g.setFont (uiFont (15.0f));
    g.drawText ("Latency", outputPanel.getX() + 18, 146, 80, 26, juce::Justification::centredLeft);
    g.setFont (uiFont (12.0f));
    g.drawText (latencyText, outputPanel.getRight() - 72, 146, 58, 26, juce::Justification::centredRight);
}

void RackPage::resized()
{
    const int H = getHeight();
    inputPanel  = { 0, 0, 150, H };
    slotsPanel  = { 154, 0, 178, H };
    editorPanel = { 336, 0, 1052, H };
    editorBody  = editorPanel.reduced (8).withTrimmedTop (36);
    touchPanel  = { 1390, 0, 150, H };
    outputPanel = { 1543, 0, getWidth() - 1543, H };

    // INPUT
    const int ix = inputPanel.getX();
    inSel.setBounds (ix + 12, 38, 128, 36);
    inA.setBounds (ix + 14, 186, 60, 32);
    inB.setBounds (ix + 80, 186, 60, 32);
    const int dy = juce::jmax (0, H - 945);   // altura extra em telas 16:10: medidores maiores, botões na base
    inMeter.setBounds (ix + 4, 248, 120, 446 + dy);
    inValue.setBounds (ix + 36, 720 + dy, 78, 32);
    inKnob.setBounds (ix + 22, 760 + dy, 106, 106);
    onBtn.setBounds (ix + 14, 892 + dy, 128, 40);

    // Slots
    const int sh = (H - 8) / slotsPerRack;
    for (int i = 0; i < slotsPerRack; ++i)
        slots[i]->setBounds (slotsPanel.getX() + 4, 4 + i * sh, slotsPanel.getWidth() - 6, sh - 5);

    windowBtn.setBounds (editorPanel.getRight() - 48, 10, 36, 30);

    // TOUCH AND SLIDE
    paramPill.setBounds (touchPanel.getX() + 12, 146, touchPanel.getWidth() - 24, 32);
    fader.setBounds (touchPanel.getX() + 20, 210, touchPanel.getWidth() - 40, 700 + dy);

    // OUTPUT
    const int ox = outputPanel.getX(), ow = outputPanel.getWidth();
    outSel.setBounds (ox + 10, 38, ow - 20, 36);
    automixBtn.setBounds (ox + 14, 116, ow - 28, 26);
    outA.setBounds (ox + 12, 186, (ow - 30) / 2, 32);
    outB.setBounds (ox + 18 + (ow - 30) / 2, 186, (ow - 30) / 2, 32);
    outMeter.setBounds (ox + 4, 248, 120, 446 + dy);
    outValue.setBounds (ox + (ow - 78) / 2, 720 + dy, 78, 32);
    outKnob.setBounds (ox + (ow - 106) / 2, 760 + dy, 106, 106);
    muteBtn.setBounds (ox + 10, 892 + dy, ow - 20, 40);
}

} // namespace mav
