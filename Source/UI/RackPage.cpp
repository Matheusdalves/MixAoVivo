// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "RackPage.h"
#include "PluginThumbs.h"
#include "PluginLook.h"
#include "RackCopy.h"

namespace mav
{

namespace RP
{
    const juce::Colour panelBg   { 0xff141416 };
    const juce::Colour panelEdge { 0xff222224 };
    const juce::Colour boxBg     { 0xff08080a };
    const juce::Colour boxEdge   { 0xff97979c };
    const juce::Colour label     { 0xffc8c8cc };
    const juce::Colour blueBg    { 0xff1a2350 };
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

    juce::PopupMenu m, colours, recent;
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
    m.addSeparator();
    RackCopy::addMenuItems (m, host, 900);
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
        g.setColour (juce::Colour (0xff1e1e20));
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
    // visual novo: anel escuro com arco azul do valor e ponteiro branco (0 dB no topo)
    auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float radius = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;
    const float startA = -juce::MathConstants<float>::pi * 0.75f, endA = juce::MathConstants<float>::pi * 0.75f;
    const float norm = (value - minV) / (maxV - minV);
    const float a = startA + (endA - startA) * norm;
    const float zeroA = startA + (endA - startA) * ((0.0f - minV) / (maxV - minV));
    const float thick = juce::jmax (3.0f, radius * 0.13f);
    const float ar = radius - thick * 0.5f;

    juce::Path track, val;
    track.addCentredArc (c.x, c.y, ar, ar, 0.0f, startA, endA, true);
    g.setColour (juce::Colour (0xff24242b));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (std::abs (a - zeroA) > 0.01f)
    {
        val.addCentredArc (c.x, c.y, ar, ar, 0.0f, juce::jmin (a, zeroA), juce::jmax (a, zeroA), true);
        g.setColour (Colours::accent);
        g.strokePath (val, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float kr = radius - thick - 3.0f;
    g.setColour (juce::Colour (0xff16161a));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (juce::Colour (0xff2c2c34));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2, 1.2f);

    g.setColour (juce::Colours::white);
    g.drawLine (c.x + std::sin (a) * kr * 0.15f, c.y - std::cos (a) * kr * 0.15f,
                c.x + std::sin (a) * kr * 0.85f, c.y - std::cos (a) * kr * 0.85f, juce::jmax (2.0f, kr * 0.12f));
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
    g.setColour (juce::Colour (0xff030305));
    g.fillRoundedRectangle (t, 4.0f);
    g.setColour (juce::Colour (0xff2c2c2e));
    g.drawRoundedRectangle (t, 4.0f, 1.0f);

    const float y = t.getBottom() - value * t.getHeight();
    juce::Rectangle<float> cap (b.getCentreX() - 17.0f, y - 30.0f, 34.0f, 60.0f);
    juce::ColourGradient grad (juce::Colour (0xff3a3a3f), 0, cap.getY(), juce::Colour (0xff141416), 0, cap.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (juce::Colour (0xff5d5d62));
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

    // Caixinha do visual novo (fileira horizontal): nome + menu, foto do plugin, IN, rodapé LT | SC | SAFE | H
    juce::Rectangle<float> cardR() const   { return getLocalBounds().toFloat().reduced (3.0f); }
    juce::Rectangle<float> headerR() const { return cardR().reduced (8.0f, 0.0f).withTrimmedTop (4.0f).withHeight (24.0f); }
    juce::Rectangle<float> menuR() const   { auto h = headerR(); return h.withLeft (h.getRight() - 22.0f); }
    juce::Rectangle<float> footR() const   { auto b = cardR().reduced (6.0f, 6.0f); return b.withTop (b.getBottom() - 20.0f); }
    juce::Rectangle<float> inR() const     { auto f = footR(); return { f.getX(), f.getY() - 26.0f, 38.0f, 20.0f }; }
    juce::Rectangle<float> picR() const
    {
        auto b = cardR().reduced (8.0f, 0.0f);
        return b.withTop (headerR().getBottom() + 4.0f).withBottom (inR().getY() - 6.0f);
    }
    juce::Rectangle<float> footCell (int c) const
    {
        auto f = footR();
        const float w[] = { 0.37f, 0.17f, 0.29f, 0.17f };
        float x = f.getX();
        for (int i = 0; i < c; ++i) x += f.getWidth() * w[i];
        return { x, f.getY(), f.getWidth() * w[c], f.getHeight() };
    }

    static void chevron (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        auto cr = r.withSizeKeepingCentre (10.0f, 6.0f);
        juce::Path p;
        p.startNewSubPath (cr.getX(), cr.getY()); p.lineTo (cr.getCentreX(), cr.getBottom()); p.lineTo (cr.getRight(), cr.getY());
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }

    void paint (juce::Graphics& g) override
    {
        auto b = cardR();
        auto* s = host.engine.getSlot (host.selectedRack, index);
        const bool sel = host.selectedSlot == index && s != nullptr;

        if (s == nullptr)
        {
            g.setColour (juce::Colour (0xff0c0c0e));
            g.fillRoundedRectangle (b.reduced (2.0f), 14.0f);
            juce::Path dash, outline;
            outline.addRoundedRectangle (b.reduced (2.0f), 14.0f);
            const float pattern[] = { 6.0f, 5.0f };
            juce::PathStrokeType (1.5f).createDashedStroke (dash, outline, pattern, 2);
            g.setColour (juce::Colour (0xff2c2c34));
            g.fillPath (dash);
            auto c = b.getCentre();
            g.setColour (juce::Colour (0xff5d5d68));
            g.drawLine (c.x - 9, c.y - 10, c.x + 9, c.y - 10, 2.2f);
            g.drawLine (c.x, c.y - 19, c.x, c.y - 1, 2.2f);
            g.setFont (uiFont (11.0f, true));
            g.drawText ("ADD PLUGIN", b.withTop (c.y + 6).withHeight (18.0f), juce::Justification::centred);
            return;
        }

        const bool byp = s->bypassed.load();
        const bool rackOn = host.engine.getRack (host.selectedRack).on.load();
        const bool active = ! byp && rackOn;
        const auto kind = PluginLook::kindOf (s->description);
        const auto kc = Colours::on;
        const auto edge = active ? kc : juce::Colour (0xff2c2c34);

        // cartão com contorno verde (ligado) ou cinza (bypass / rack desligado), como no Overview
        if (sel)
        {
            g.setColour (kc.withAlpha (0.16f));
            g.fillRoundedRectangle (b, 16.0f);
        }
        g.setColour (juce::Colour (0xff101013));
        g.fillRoundedRectangle (b.reduced (2.0f), 14.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (b.reduced (2.5f), 14.0f, sel ? 2.6f : 1.8f);

        // nome + menu
        auto hr = headerR();
        chevron (g, menuR(), juce::Colour (0xff8b8b96));
        hr.removeFromRight (22.0f);
        g.setColour (active ? juce::Colours::white : Colours::textDim);
        g.setFont (uiFont (13.0f, true));
        g.drawFittedText (s->getName(), hr.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);

        // foto do plugin (como antes); sem foto ainda, o ícone do tipo
        auto pic = picR();
        if (auto img = PluginThumbs::get().find (s->description); img.isValid())
        {
            const auto dest = juce::RectanglePlacement (juce::RectanglePlacement::centred).appliedTo (img.getBounds().toFloat(), pic);
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip;
            clip.addRoundedRectangle (dest, 7.0f);
            g.reduceClipRegion (clip);
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.setOpacity (active ? 1.0f : 0.35f);
            g.drawImage (img, dest);
        }
        else
        {
            PluginLook::drawIcon (g, pic.withSizeKeepingCentre (juce::jmin (pic.getWidth(), pic.getHeight()) * 0.55f,
                                                                juce::jmin (pic.getWidth(), pic.getHeight()) * 0.55f), kind, edge);
        }

        // IN (ativo/bypass) + formato
        auto ir = inR();
        g.setColour (active ? kc.withAlpha (0.18f) : juce::Colour (0xff0d0d10));
        g.fillRoundedRectangle (ir, 5.0f);
        g.setColour (active ? kc : juce::Colour (0xff3a3a42));
        g.drawRoundedRectangle (ir, 5.0f, 1.2f);
        g.setFont (uiFont (11.0f, true));
        g.drawText ("IN", ir, juce::Justification::centred);
        const auto fmt = s->description.pluginFormatName;
        g.setColour (Colours::textDim);
        g.setFont (uiFont (10.0f, true));
        g.drawText (fmt == "AudioUnit" ? juce::String ("AU") : fmt, ir.withX (ir.getRight() + 6).withWidth (footR().getRight() - ir.getRight() - 6),
                    juce::Justification::centredRight);

        // rodapé: LT | SC | SAFE | H
        g.setFont (uiFont (10.0f, true));
        const juce::uint16 safeBit = (juce::uint16) (1u << (ScopeItem::Plugin1 + index));
        const bool safe = (host.show.recallSafe[(size_t) host.selectedRack] & safeBit) != 0;
        bool hot = false;
        for (auto& hp : host.show.hotPlugins) hot = hot || (hp.rack == host.selectedRack && hp.slot == index);
        const bool sc = s->instance != nullptr && s->instance->getBusCount (true) > 1;
        const int lat = s->latency.load();
        const juce::String texts[] = { "LT " + juce::String (juce::roundToInt (lat * 1000.0 / juce::jmax (1.0, host.engine.getSampleRate()))) + "ms",
                                       "SC", "SAFE", "H" };
        const bool on[] = { false, sc, safe, hot };
        const juce::Colour onCols[] = { RP::label, Colours::accent, Colours::safe, Colours::on };
        for (int c = 0; c < 4; ++c)
        {
            auto cell = footCell (c).reduced (1.0f, 0.0f);
            g.setColour (on[c] ? onCols[c].withAlpha (0.2f) : juce::Colour (0xff141418));
            g.fillRoundedRectangle (cell, 4.0f);
            g.setColour (on[c] ? onCols[c].withAlpha (0.8f) : juce::Colour (0xff24242b));
            g.drawRoundedRectangle (cell, 4.0f, 1.0f);
            g.setColour (c == 0 ? RP::label : (on[c] ? onCols[c] : juce::Colour (0xff5d5d68)));
            g.drawFittedText (texts[c], cell.reduced (2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* s = host.engine.getSlot (host.selectedRack, index);
        const auto pos = e.position;
        if (s == nullptr || e.mods.isPopupMenu() || menuR().contains (pos))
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
        if (host.engine.getSlot (host.selectedRack, index) != nullptr && (headerR().contains (e.position) || picR().contains (e.position)))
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
    b.border = juce::Colour (0xff2c2c2e);
    b.chevron = true;
    b.bold = false;
    b.fontSize = 15.0f;
    b.just = juce::Justification::centredLeft;
}

static void styleAB (Btn& b)
{
    b.offColour = juce::Colour (0xff050507);
    b.onColour = RP::blueBg;
    b.border = juce::Colour (0xff444449);
    b.onBorder = Colours::accent;
    b.onText = Colours::accent;
    b.bold = false;
    b.fontSize = 18.0f;
    b.corner = 7.0f;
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

    onBtn.offColour = juce::Colour (0xff050507);
    onBtn.onColour = juce::Colour (0xff0f2a1c);
    onBtn.border = juce::Colour (0xff444449);
    onBtn.onBorder = Colours::on.darker (0.3f);
    onBtn.onText = Colours::on;
    onBtn.bold = false;
    onBtn.fontSize = 18.0f;
    onBtn.corner = 9.0f;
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
    windowBtn.textColour = juce::Colour (0xff87878c);
    windowBtn.setTooltip ("Abrir o plugin numa janela separada / trazer de volta");
    windowBtn.onClick = [this] { if (host.engine.getSlot (host.selectedRack, host.selectedSlot)) host.togglePlugin (host.selectedRack, host.selectedSlot); };

    // ---- TOUCH AND SLIDE ----
    paramPill.offColour = juce::Colour (0xff0c0c0e);
    paramPill.border = juce::Colour (0xff2c2c2e);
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

    automixBtn.offColour = juce::Colour (0xff0c0c0e);
    automixBtn.textColour = juce::Colour (0xff39393e);
    automixBtn.onColour = juce::Colour (0xff241d45);
    automixBtn.onText = juce::Colour (0xffc4b5ff);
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

    muteBtn.offColour = juce::Colour (0xff050507);
    muteBtn.onColour = juce::Colour (0xff3a1018);
    muteBtn.border = juce::Colour (0xff444449);
    muteBtn.onBorder = Colours::mute;
    muteBtn.onText = juce::Colour (0xffff6b7a);
    muteBtn.bold = false;
    muteBtn.fontSize = 18.0f;
    muteBtn.corner = 9.0f;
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
    // visual novo: fundo preto, cartões arredondados
    g.fillAll (Colours::background);
    auto card = [&g] (juce::Rectangle<int> r, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r.toFloat(), 14.0f);
        g.setColour (Colours::stripEdge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 14.0f, 1.0f);
    };
    card (inputPanel, Colours::panel);
    card (outputPanel, Colours::panel);
    card (slotsPanel, Colours::panel);
    card (editorPanel, juce::Colour (0xff0b0b0d));
    card (touchPanel, Colours::panel);

    // fileira de plugins: título e a linha que liga IN -> plugins -> OUT
    g.setColour (Colours::textDim);
    g.setFont (uiFont (11.0f, true));
    const auto& rk = host.engine.getRack (host.selectedRack);
    g.drawText (juce::String ("CADEIA DE PLUGINS   ") + juce::String (host.selectedRack + 1) + juce::String::fromUTF8 (" \xc2\xb7 ") + rk.name.toUpperCase(),
                slotsPanel.reduced (18, 0).withHeight (30), juce::Justification::centredLeft);
    g.drawText ("LAT " + latencyText, slotsPanel.reduced (18, 0).withHeight (30), juce::Justification::centredRight);
    if (slots.size() > 0)
    {
        const float ly = (float) slots[0]->getBounds().getCentreY();
        g.setColour (juce::Colour (0xff24242b));
        g.fillRect ((float) slotsPanel.getX() + 16.0f, ly - 1.0f, (float) slotsPanel.getWidth() - 32.0f, 2.0f);
        for (auto x : { slotsPanel.getX() + 30, slotsPanel.getRight() - 30 })
        {
            auto c = juce::Rectangle<float> (46.0f, 46.0f).withCentre ({ (float) x, ly });
            g.setColour (Colours::panel);
            g.fillEllipse (c);
            g.setColour (juce::Colour (0xff34343c));
            g.drawEllipse (c, 2.0f);
            g.setColour (juce::Colour (0xffb8b8c2));
            g.setFont (uiFont (11.0f, true));
            g.drawText (x < slotsPanel.getCentreX() ? "IN" : "OUT", c, juce::Justification::centred);
        }
    }

    // área do plugin
    auto* s = host.engine.getSlot (host.selectedRack, host.selectedSlot);
    if (s == nullptr || host.isPluginOpen (host.selectedRack, host.selectedSlot))
    {
        g.setColour (Colours::textDim.withAlpha (0.6f));
        g.setFont (uiFont (16.0f));
        g.drawText (s == nullptr ? "Clique em ADD PLUGIN para inserir um plugin" : "O plugin está aberto numa janela separada (o ícone no canto traz de volta)"_t,
                    editorBody, juce::Justification::centred);
    }
    if (s != nullptr)
    {
        auto hdr = editorPanel.reduced (16, 0).withHeight (36);
        auto ic = hdr.removeFromLeft (26).toFloat().withSizeKeepingCentre (24.0f, 24.0f);
        const auto kind = PluginLook::kindOf (s->description);
        const bool ligado = ! s->bypassed.load() && host.engine.getRack (host.selectedRack).on.load();
        const auto ec = ligado ? Colours::on : juce::Colour (0xff5d5d68);
        g.setColour (ec);
        g.drawRoundedRectangle (ic, 7.0f, 1.8f);
        PluginLook::drawIcon (g, ic.reduced (6.0f), kind, ec);
        g.setColour (Colours::text);
        g.setFont (uiFont (15.0f, true));
        g.drawText (s->getName(), hdr.withTrimmedLeft (10).withTrimmedRight (60), juce::Justification::centredLeft);
    }

    // TOUCH AND SLIDE
    g.setColour (Colours::textDim);
    g.setFont (uiFont (11.0f, true));
    g.drawFittedText ("TOUCH\nAND\nSLIDE", touchPanel.getX(), touchPanel.getY() + 16, touchPanel.getWidth(), 48, juce::Justification::centred, 3);

    // títulos
    g.drawText ("ENTRADA", inputPanel.withHeight (34), juce::Justification::centred);
    g.drawText (juce::String::fromUTF8 ("SA\xc3\x8d" "DA"), outputPanel.withHeight (34), juce::Justification::centred);

    // nomes dos canais e latência
    g.setColour (RP::label);
    g.setFont (uiFont (11.0f));
    g.drawFittedText (inSel.getTooltip(), inSel.getBounds().withY (inSel.getBottom() + 2).withHeight (22).reduced (4, 0), juce::Justification::centredLeft, 1, 0.7f);
    g.drawFittedText (outSel.getTooltip(), outSel.getBounds().withY (outSel.getBottom() + 2).withHeight (22).reduced (4, 0), juce::Justification::centredLeft, 1, 0.7f);
    auto latR = juce::Rectangle<int> (outputPanel.getX() + 12, automixBtn.getBottom() + 6, outputPanel.getWidth() - 24, 24);
    g.setColour (Colours::textDim);
    g.drawText ("Latency", latR, juce::Justification::centredLeft);
    g.setColour (Colours::text);
    g.drawText (latencyText, latR, juce::Justification::centredRight);
}

void RackPage::resized()
{
    // Visual novo: ENTRADA na ponta esquerda, SAÍDA na ponta direita, plugins no meio
    // (fileira de 8 caixinhas em cima, janela do plugin embaixo, TOUCH AND SLIDE fino ao lado).
    const int H = getHeight(), W = getWidth();
    const int sideW = 164, gap = 8, touchW = 96;
    inputPanel  = { 0, 0, sideW, H };
    outputPanel = { W - sideW, 0, sideW, H };
    touchPanel  = { outputPanel.getX() - gap - touchW, 0, touchW, H };
    const int mx = inputPanel.getRight() + gap, mw = touchPanel.getX() - gap - mx;
    slotsPanel  = { mx, 0, mw, 214 };
    editorPanel = { mx, slotsPanel.getBottom() + gap, mw, H - slotsPanel.getBottom() - gap };
    editorBody  = editorPanel.reduced (8).withTrimmedTop (32);

    // ENTRADA
    const int ix = inputPanel.getX() + 12, iw = sideW - 24;
    inSel.setBounds (ix, 38, iw, 32);
    inA.setBounds (ix, 104, iw / 2 - 3, 28);
    inB.setBounds (ix + iw / 2 + 3, 104, iw / 2 - 3, 28);
    const int dy = juce::jmax (0, H - 945);   // altura extra em telas 16:10: medidores maiores, botões na base
    inMeter.setBounds (inputPanel.getX() + 2, 148, 120, 546 + dy);
    inValue.setBounds (inputPanel.getX() + (sideW - 78) / 2, 712 + dy, 78, 30);
    inKnob.setBounds (inputPanel.getX() + (sideW - 104) / 2, 750 + dy, 104, 104);
    onBtn.setBounds (ix, H - 54, iw, 42);

    // Slots: fileira horizontal entre IN e OUT
    const int sx = slotsPanel.getX() + 62, sw = slotsPanel.getWidth() - 124;
    const int cw = sw / slotsPerRack;
    for (int i = 0; i < slotsPerRack; ++i)
        slots[i]->setBounds (sx + i * cw, 30, cw, slotsPanel.getHeight() - 38);

    windowBtn.setBounds (editorPanel.getRight() - 46, editorPanel.getY() + 4, 36, 28);

    // TOUCH AND SLIDE
    paramPill.setBounds (touchPanel.getX() + 6, touchPanel.getY() + 72, touchPanel.getWidth() - 12, 30);
    fader.setBounds (touchPanel.getX() + 8, touchPanel.getY() + 112, touchPanel.getWidth() - 16, H - 130);

    // SAÍDA
    const int ox = outputPanel.getX() + 12, ow = sideW - 24;
    outSel.setBounds (ox, 38, ow, 32);
    automixBtn.setBounds (ox, 98, ow, 24);
    outA.setBounds (ox, 160, ow / 2 - 3, 28);
    outB.setBounds (ox + ow / 2 + 3, 160, ow / 2 - 3, 28);
    outMeter.setBounds (outputPanel.getX() + 2, 200, 120, 494 + dy);
    outValue.setBounds (outputPanel.getX() + (sideW - 78) / 2, 712 + dy, 78, 30);
    outKnob.setBounds (outputPanel.getX() + (sideW - 104) / 2, 750 + dy, 104, 104);
    muteBtn.setBounds (ox, H - 54, ow, 42);
}

} // namespace mav
