// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "Show.h"
#include "Engine/BandAuto.h"

namespace mav
{

juce::String keyActionName (KeyAction a)
{
    switch (a)
    {
        case KeyAction::None:            return "Nenhuma"_t;
        case KeyAction::NextSnapshot:    return "Next Snapshot";
        case KeyAction::PrevSnapshot:    return "Previous Snapshot";
        case KeyAction::RecallSnapshot:  return "Recall Snapshot";
        case KeyAction::StoreSnapshot:   return "Store Snapshot";
        case KeyAction::TapTempo:        return "Tap Tempo";
        case KeyAction::NextRack:        return "Next Rack";
        case KeyAction::PrevRack:        return "Previous Rack";
        case KeyAction::MuteRack:        return "Mute Rack";
        case KeyAction::RackOn:          return "Rack ON";
        case KeyAction::MuteAll:         return "Mute All";
        case KeyAction::Undo:            return "Undo";
        case KeyAction::OpenHotPlugin:   return "Open Hot Plugin";
        case KeyAction::CloseAllWindows: return "Close Plugin Windows";
        case KeyAction::GoToPage:        return "Go to Page";
        case KeyAction::NumActions:      break;
    }
    return {};
}

//==============================================================================
juce::ValueTree Snapshot::toTree() const
{
    juce::ValueTree t ("SNAPSHOT");
    t.setProperty ("name", name, nullptr);
    t.setProperty ("notes", notes, nullptr);
    t.setProperty ("midi", midiProgram, nullptr);
    t.setProperty ("bpm", bpm, nullptr);
    t.setProperty ("scopeBpm", scopeBpm, nullptr);
    t.setProperty ("scopeWindows", scopeWindows, nullptr);
    t.setProperty ("scopeHot", scopeHot, nullptr);
    juce::StringArray hp;
    for (auto& h : hot) hp.add (juce::String (h.rack) + ":" + juce::String (h.slot));
    t.setProperty ("hot", hp.joinIntoString (","), nullptr);
    t.setProperty ("windows", windows.joinIntoString (","), nullptr);
    juce::StringArray sc;
    for (auto s : scope) sc.add (juce::String::toHexString ((int) s));
    t.setProperty ("scope", sc.joinIntoString (","), nullptr);
    t.appendChild (racks.createCopy(), nullptr);
    return t;
}

Snapshot Snapshot::fromTree (const juce::ValueTree& t)
{
    Snapshot s;
    s.name = t["name"].toString();
    s.notes = t["notes"].toString();
    s.midiProgram = (int) t.getProperty ("midi", -1);
    s.bpm = (double) t.getProperty ("bpm", 120.0);
    s.scopeBpm = (bool) t.getProperty ("scopeBpm", true);
    s.scopeWindows = (bool) t.getProperty ("scopeWindows", false);
    s.scopeHot = (bool) t.getProperty ("scopeHot", false);
    {
        juce::StringArray hp;
        hp.addTokens (t["hot"].toString(), ",", {});
        for (int i = 0; i < juce::jmin (12, hp.size()); ++i)
            s.hot[(size_t) i] = { hp[i].upToFirstOccurrenceOf (":", false, false).getIntValue(),
                                  hp[i].fromFirstOccurrenceOf (":", false, false).getIntValue() };
    }
    s.windows.addTokens (t["windows"].toString(), ",", {});
    s.windows.removeEmptyStrings();
    juce::StringArray sc;
    sc.addTokens (t["scope"].toString(), ",", {});
    for (int i = 0; i < maxRacks && i < sc.size(); ++i)
        s.scope[(size_t) i] = (juce::uint16) sc[i].getHexValue32();
    auto r = t.getChildWithName ("RACKS");
    if (r.isValid()) s.racks = r.createCopy();
    return s;
}

//==============================================================================
Show::Show (RackEngine& e) : engine (e)
{
    for (auto& p : customPages) p.fill (-1);
    for (int pg = 0; pg < 4; ++pg)
        for (int i = 0; i < 16; ++i)
            customPages[(size_t) pg][(size_t) i] = pg * 16 + i;

    // User keys padrão (como vêm de fábrica num rack de show)
    const KeyAction defaults[] = { KeyAction::PrevSnapshot, KeyAction::NextSnapshot, KeyAction::StoreSnapshot, KeyAction::Undo,
                                   KeyAction::TapTempo, KeyAction::MuteAll, KeyAction::PrevRack, KeyAction::NextRack,
                                   KeyAction::CloseAllWindows };
    const char* keys[] = { "cursor left", "cursor right", "ctrl + S", "ctrl + Z", "T", "M", "cursor up", "cursor down", "escape" };
    for (int i = 0; i < 9; ++i)
    {
        userKeys[(size_t) i].action = defaults[i];
        userKeys[(size_t) i].keyPress = keys[i];
    }

    startTimer (33);
}

Show::~Show() { stopTimer(); }

juce::Array<int> Show::linkedRacks (int rack, LinkWhat what) const
{
    juce::Array<int> result { rack };
    const int g = engine.getRack (rack).linkGroup;
    if (g <= 0 || g > numLinkGroups) return result;
    const auto& lg = engine.linkGroups[g - 1];
    const bool linked = what == LinkWhat::Gain ? lg.gain : what == LinkWhat::Mute ? lg.mute : lg.plugins;
    if (lg.on && linked)
        for (int i = 0; i < maxRacks; ++i)
            if (i != rack && engine.getRack (i).linkGroup == g && engine.getRack (i).used.load())
                result.add (i);
    return result;
}

void Show::setInGain (int rack, float db)   { for (auto r : linkedRacks (rack, LinkWhat::Gain)) engine.getRack (r).inGainDb = juce::jlimit (-60.0f, 24.0f, db); touch(); }
void Show::setOutGain (int rack, float db)  { for (auto r : linkedRacks (rack, LinkWhat::Gain)) engine.getRack (r).outGainDb = juce::jlimit (-60.0f, 24.0f, db); touch(); }
void Show::setMute (int rack, bool m)       { for (auto r : linkedRacks (rack, LinkWhat::Mute)) engine.getRack (r).mute = m; touch(); }
void Show::setOn (int rack, bool o)         { for (auto r : linkedRacks (rack, LinkWhat::Mute)) engine.getRack (r).on = o; touch(); }

void Show::setBypass (int rack, int slot, bool b)
{
    const auto id = engine.getSlot (rack, slot) != nullptr ? engine.getSlot (rack, slot)->description.createIdentifierString() : juce::String();
    for (auto r : linkedRacks (rack, LinkWhat::Plugins))
        if (auto* s = engine.getSlot (r, slot))
            if (r == rack || s->description.createIdentifierString() == id)
                s->bypassed = b;
    engine.updateDelays();
    touch();
}

void Show::setAutomix (int rack, bool on, int mode, float weightDb)
{
    for (auto r : linkedRacks (rack, LinkWhat::Gain))
    {
        auto& R = engine.getRack (r);
        R.automixOn = on;
        R.automixMode = juce::jlimit (0, 2, mode);
        R.automixWeightDb = juce::jlimit (-15.0f, 15.0f, weightDb);
    }
    touch();
}

void Show::setRackName (int rack, const juce::String& n)    { engine.getRack (rack).name = n; engine.getRack (rack).used = true; touch(); }
void Show::setRackColour (int rack, juce::Colour c)         { engine.getRack (rack).colour = c; touch(); }

void Show::setInput (int rack, bool b, IOSel sel)
{
    auto& r = engine.getRack (rack);
    const int before = r.numChannels();
    (b ? r.inB : r.inA) = sel.encode();
    r.used = true;
    if (r.numChannels() != before)
        engine.refreshRackChannels (rack);
    markDirty();
}

void Show::setOutput (int rack, bool b, IOSel sel)
{
    auto& r = engine.getRack (rack);
    (b ? r.outB : r.outA) = sel.encode();
    if (b && sel.isValid()) r.outBOn = true;
    r.used = true;
    markDirty();
}

//==============================================================================
juce::ValueTree Show::captureRack (int i, bool includePlugins) const
{
    auto& r = engine.getRack (i);
    juce::ValueTree t ("RACK");
    t.setProperty ("index", i, nullptr);
    t.setProperty ("used", r.used.load(), nullptr);
    t.setProperty ("name", r.name, nullptr);
    t.setProperty ("colour", r.colour.toString(), nullptr);
    t.setProperty ("inA", r.inA.load(), nullptr);
    t.setProperty ("inB", r.inB.load(), nullptr);
    t.setProperty ("outA", r.outA.load(), nullptr);
    t.setProperty ("outB", r.outB.load(), nullptr);
    t.setProperty ("useInB", r.useInB.load(), nullptr);
    t.setProperty ("outBOn", r.outBOn.load(), nullptr);
    t.setProperty ("inGain", r.inGainDb.load(), nullptr);
    t.setProperty ("outGain", r.outGainDb.load(), nullptr);
    t.setProperty ("on", r.on.load(), nullptr);
    t.setProperty ("mute", r.mute.load(), nullptr);
    t.setProperty ("amOn", r.automixOn.load(), nullptr);
    t.setProperty ("amMode", r.automixMode.load(), nullptr);
    t.setProperty ("amWeight", r.automixWeightDb.load(), nullptr);
    t.setProperty ("latGroup", r.latencyGroup, nullptr);
    t.setProperty ("linkGroup", r.linkGroup, nullptr);

    for (int s = 0; s < slotsPerRack; ++s)
        if (auto* slot = r.owned[s].get())
        {
            juce::ValueTree st ("SLOT");
            st.setProperty ("index", s, nullptr);
            st.setProperty ("bypass", slot->bypassed.load(), nullptr);
            if (auto xml = slot->description.createXml())
                st.setProperty ("desc", xml->toString (juce::XmlElement::TextFormat().singleLine()), nullptr);
            if (includePlugins && slot->instance != nullptr)
            {
                juce::MemoryBlock mb;
                slot->instance->getStateInformation (mb);
                st.setProperty ("state", mb.toBase64Encoding(), nullptr);
            }
            t.appendChild (st, nullptr);
        }
    return t;
}

void Show::applyPlugin (int rack, int slotIndex, const juce::ValueTree& st)
{
    if (! st.isValid())
    {
        engine.removePlugin (rack, slotIndex);
        return;
    }

    juce::PluginDescription desc;
    if (auto xml = juce::parseXML (st["desc"].toString()))
        desc.loadFromXml (*xml);

    juce::MemoryBlock state;
    if (st.hasProperty ("state"))
        state.fromBase64Encoding (st["state"].toString());

    auto* cur = engine.getSlot (rack, slotIndex);
    if (cur != nullptr && cur->description.createIdentifierString() == desc.createIdentifierString())
    {
        if (state.getSize() > 0)
        {
            juce::MemoryBlock now;
            cur->instance->getStateInformation (now);
            if (now != state)
                cur->instance->setStateInformation (state.getData(), (int) state.getSize());
        }
    }
    else
    {
        const auto err = engine.loadPlugin (rack, slotIndex, desc, state.getSize() > 0 ? &state : nullptr);
        if (err.isNotEmpty())
        {
            lastError = desc.name + ": " + err;
            return;
        }
    }

    if (auto* s = engine.getSlot (rack, slotIndex))
        s->bypassed = (bool) st.getProperty ("bypass", false);
}

void Show::applyRack (int i, const juce::ValueTree& t, juce::uint16 items, bool applyConfig)
{
    auto& r = engine.getRack (i);

    if (applyConfig)
    {
        const int before = r.numChannels();
        r.used = (bool) t.getProperty ("used", false);
        r.inA = (int) t.getProperty ("inA", -1);
        r.inB = (int) t.getProperty ("inB", -1);
        r.outA = (int) t.getProperty ("outA", -1);
        r.outB = (int) t.getProperty ("outB", -1);
        r.useInB = (bool) t.getProperty ("useInB", false);
        r.outBOn = (bool) t.getProperty ("outBOn", false);
        r.latencyGroup = (int) t.getProperty ("latGroup", 0);
        r.linkGroup = (int) t.getProperty ("linkGroup", 0);
        if (r.numChannels() != before)
            engine.refreshRackChannels (i);
    }

    auto has = [items] (int item) { return (items & (1u << item)) != 0; };
    if (has (ScopeItem::InputGain))  r.inGainDb = (float) t.getProperty ("inGain", 0.0f);
    if (has (ScopeItem::OutputGain)) r.outGainDb = (float) t.getProperty ("outGain", 0.0f);
    if (has (ScopeItem::Mute))       r.mute = (bool) t.getProperty ("mute", false);
    if (has (ScopeItem::On))         r.on = (bool) t.getProperty ("on", true);
    if (has (ScopeItem::Name))
    {
        if (t.hasProperty ("name")) r.name = t["name"].toString();
        if (t.hasProperty ("colour")) r.colour = juce::Colour::fromString (t["colour"].toString());
    }
    if (has (ScopeItem::Automix))
    {
        r.automixOn = (bool) t.getProperty ("amOn", false);
        r.automixMode = (int) t.getProperty ("amMode", 0);
        r.automixWeightDb = (float) t.getProperty ("amWeight", 0.0f);
    }

    for (int s = 0; s < slotsPerRack; ++s)
        if (has (ScopeItem::Plugin1 + s))
        {
            juce::ValueTree st;
            for (auto c : t)
                if (c.hasType ("SLOT") && (int) c["index"] == s) { st = c; break; }
            applyPlugin (i, s, st);
        }
}

//==============================================================================
void Show::pushUndo()
{
    UndoState u;
    u.racks = juce::ValueTree ("RACKS");
    for (int i = 0; i < maxRacks; ++i)
        if (engine.getRack (i).used.load())
            u.racks.appendChild (captureRack (i), nullptr);
    u.snaps = snapshots;
    u.current = current;
    u.bpm = engine.getBpm();
    undoStack.push_back (std::move (u));
    while (undoStack.size() > 10)
        undoStack.pop_front();
}

void Show::undo()
{
    if (undoStack.empty())
        return;
    auto u = std::move (undoStack.back());
    undoStack.pop_back();

    for (int i = 0; i < maxRacks; ++i)
    {
        auto t = u.racks.getChildWithProperty ("index", i);
        if (t.isValid())
            applyRack (i, t, ScopeItem::all, true);
        else if (engine.getRack (i).used.load())
            engine.clearRack (i);
    }
    snapshots = u.snaps;
    current = u.current;
    engine.setBpm (u.bpm);
    engine.updateDelays();
    edited = false;
    markDirty();
}

static juce::uint32 ignoreDirtyUntil = 0;

void Show::recall (int index)
{
    if (recallLocked || ! juce::isPositiveAndBelow (index, (int) snapshots.size()))
        return;

    pushUndo();
    lastError.clear();
    const auto& snap = snapshots[(size_t) index];
    const auto t0 = juce::Time::getMillisecondCounterHiRes();

    for (int i = 0; i < maxRacks; ++i)
    {
        const juce::uint16 items = (juce::uint16) (snap.scope[(size_t) i] & ~recallSafe[(size_t) i]);
        if (items == 0)
            continue;
        auto t = snap.racks.getChildWithProperty ("index", i);
        if (! t.isValid())
        {
            if (! engine.getRack (i).used.load())
                continue;
            t = juce::ValueTree ("RACK"); // rack não existia nesse snapshot: volta ao padrão
            t.setProperty ("name", engine.getRack (i).name, nullptr);
            t.setProperty ("colour", engine.getRack (i).colour.toString(), nullptr);
        }
        applyRack (i, t, items, false);
    }

    if (snap.scopeBpm && ! safeBpm)
        engine.setBpm (snap.bpm);
    if (snap.scopeWindows && ! safeWindows && setOpenWindows)
        setOpenWindows (snap.windows);
    if (snap.scopeHot && ! safeHot)
        hotPlugins = snap.hot;

    engine.updateDelays();
    current = index;
    edited = false;
    ignoreDirtyUntil = juce::Time::getMillisecondCounter() + 700;
    juce::Logger::writeToLog ("Recall " + juce::String (index + 1) + " \"" + snap.name + "\" em "
                              + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 1) + " ms"
                              + (lastError.isNotEmpty() ? " | erro: " + lastError : juce::String()));
    markDirty();
}

void Show::store (int index)
{
    if (recallLocked || ! juce::isPositiveAndBelow (index, (int) snapshots.size()))
        return;
    if (historyOnStore) pendingHistory = true;
    pushUndo();
    auto& snap = snapshots[(size_t) index];
    snap.racks = juce::ValueTree ("RACKS");
    for (int i = 0; i < maxRacks; ++i)
        if (engine.getRack (i).used.load())
            snap.racks.appendChild (captureRack (i), nullptr);
    snap.bpm = engine.getBpm();
    snap.hot = hotPlugins;
    if (getOpenWindows) snap.windows = getOpenWindows();
    current = index;
    edited = false;
    markDirty();
}

int Show::insertSnapshot (int at, const juce::String& name)
{
    at = juce::jlimit (0, (int) snapshots.size(), at);
    Snapshot s;
    s.name = name.isNotEmpty() ? name : "Snapshot " + juce::String (snapshots.size() + 1);
    snapshots.insert (snapshots.begin() + at, s);
    if (current >= at) ++current;
    store (at);
    return at;
}

int Show::storeNew (const juce::String& name) { return insertSnapshot (current + 1, name); }

void Show::deleteSnapshot (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) snapshots.size()))
        return;
    pushUndo();
    snapshots.erase (snapshots.begin() + index);
    if (current == index) current = -1;
    else if (current > index) --current;
    markDirty();
}

void Show::duplicateSnapshot (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) snapshots.size()))
        return;
    pushUndo();
    auto copy = snapshots[(size_t) index];
    copy.name += " (2)";
    copy.midiProgram = -1;
    snapshots.insert (snapshots.begin() + index + 1, copy);
    if (current > index) ++current;
    markDirty();
}

void Show::moveSnapshot (int index, int delta)
{
    const int to = index + delta;
    if (! juce::isPositiveAndBelow (index, (int) snapshots.size()) || ! juce::isPositiveAndBelow (to, (int) snapshots.size()))
        return;
    std::swap (snapshots[(size_t) index], snapshots[(size_t) to]);
    if (current == index) current = to; else if (current == to) current = index;
    markDirty();
}

void Show::renameSnapshot (int index, const juce::String& n)
{
    if (juce::isPositiveAndBelow (index, (int) snapshots.size()))
    {
        snapshots[(size_t) index].name = n;
        markDirty();
    }
}

void Show::copyScope (int fromRack, int toRack)
{
    for (auto& s : snapshots)
        s.scope[(size_t) toRack] = s.scope[(size_t) fromRack];
    markDirty();
}

void Show::handleProgramChange (int program)
{
    if (! midiPcEnabled) return;
    for (int i = 0; i < (int) snapshots.size(); ++i)
        if (programFor (i) == program)
        {
            recall (i);
            return;
        }
}

//==============================================================================
bool Show::saveRackPreset (int rack, const juce::File& f) const
{
    juce::ValueTree t ("MIXAOVIVO_RACK");
    t.appendChild (captureRack (rack), nullptr);
    if (auto xml = t.createXml())
        return xml->writeTo (f);
    return false;
}

bool Show::loadRackPreset (int rack, const juce::File& f)
{
    auto xml = juce::parseXML (f);
    if (xml == nullptr) return false;
    auto t = juce::ValueTree::fromXml (*xml).getChildWithName ("RACK");
    if (! t.isValid()) return false;
    // Preset traz nome, ganhos, automix e plugins; a patch (entradas/saídas) continua a do rack.
    applyRack (rack, t, ScopeItem::all, false);
    engine.getRack (rack).used = true;
    engine.updateDelays();
    touch();
    return true;
}

void Show::copyRack (int from, int to)
{
    if (from == to) return;
    auto t = captureRack (from);
    applyRack (to, t, ScopeItem::all, false);
    auto& r = engine.getRack (to);
    r.used = true;
    r.latencyGroup = engine.getRack (from).latencyGroup;
    engine.updateDelays();
    touch();
}

//==============================================================================
void Show::copyRackToClipboard (int rack)
{
    rackClipboard = captureRack (rack);
}

static juce::String slotNameFromTree (const juce::ValueTree& st)
{
    if (! st.isValid()) return {};
    juce::PluginDescription d;
    if (auto xml = juce::parseXML (st["desc"].toString()))
        d.loadFromXml (*xml);
    return d.name;
}

juce::String Show::clipboardPluginName (int slot) const
{
    for (auto c : rackClipboard)
        if (c.hasType ("SLOT") && (int) c["index"] == slot)
            return slotNameFromTree (c);
    return {};
}

void Show::pasteRack (int to, juce::uint32 items)
{
    if (! rackClipboard.isValid() || ! juce::isPositiveAndBelow (to, maxRacks) || items == 0)
        return;
    pushUndo();
    const auto t = rackClipboard;
    auto& r = engine.getRack (to);
    auto has = [items] (int item) { return (items & (1u << item)) != 0; };

    // Patch primeiro: os plugins colados já entram com o número de canais certo
    const int before = r.numChannels();
    if (has (CopyItem::Inputs))
    {
        r.inA = (int) t.getProperty ("inA", -1);
        r.inB = (int) t.getProperty ("inB", -1);
        r.useInB = (bool) t.getProperty ("useInB", false);
    }
    if (has (CopyItem::Outputs))
    {
        r.outA = (int) t.getProperty ("outA", -1);
        r.outB = (int) t.getProperty ("outB", -1);
        r.outBOn = (bool) t.getProperty ("outBOn", false);
    }
    if (r.numChannels() != before)
        engine.refreshRackChannels (to);
    if (has (CopyItem::Groups))
    {
        r.latencyGroup = (int) t.getProperty ("latGroup", 0);
        r.linkGroup = (int) t.getProperty ("linkGroup", 0);
    }

    juce::uint16 scope = 0;
    auto map = [&] (int copyItem, int scopeItem) { if (has (copyItem)) scope |= (juce::uint16) (1u << scopeItem); };
    map (CopyItem::InGain, ScopeItem::InputGain);
    map (CopyItem::OutGain, ScopeItem::OutputGain);
    map (CopyItem::Mute, ScopeItem::Mute);
    map (CopyItem::On, ScopeItem::On);
    map (CopyItem::Automix, ScopeItem::Automix);
    for (int s = 0; s < slotsPerRack; ++s)
        map (CopyItem::Plugin1 + s, ScopeItem::Plugin1 + s);
    lastError.clear();
    applyRack (to, t, scope, false);

    if (has (CopyItem::Name) && t.hasProperty ("name"))     r.name = t["name"].toString();
    if (has (CopyItem::Colour) && t.hasProperty ("colour")) r.colour = juce::Colour::fromString (t["colour"].toString());
    r.used = true;
    engine.updateDelays();
    juce::Logger::writeToLog ("Colar rack " + juce::String (rackClipboardSource() + 1) + " -> " + juce::String (to + 1)
                              + " (itens " + juce::String::toHexString ((int) items) + ")"
                              + (lastError.isNotEmpty() ? " | erro: " + lastError : juce::String()));
    touch();
}

void Show::copyPluginToClipboard (int rack, int slot)
{
    pluginClipboard = {};
    for (auto c : captureRack (rack))
        if (c.hasType ("SLOT") && (int) c["index"] == slot)
            pluginClipboard = c.createCopy();
}

juce::String Show::pluginClipboardName() const { return slotNameFromTree (pluginClipboard); }

void Show::pastePlugin (int rack, int slot)
{
    if (! pluginClipboard.isValid() || ! juce::isPositiveAndBelow (rack, maxRacks) || ! juce::isPositiveAndBelow (slot, slotsPerRack))
        return;
    pushUndo();
    auto st = pluginClipboard.createCopy();
    st.setProperty ("index", slot, nullptr);
    lastError.clear();
    applyPlugin (rack, slot, st);
    engine.getRack (rack).used = true;
    engine.updateDelays();
    if (lastError.isNotEmpty())
        juce::Logger::writeToLog ("Colar plugin: erro: " + lastError);
    touch();
}

//==============================================================================
void Show::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.isEmpty() && now - taps.getLast() > 2000.0)
        taps.clear();
    taps.add (now);
    while (taps.size() > 5)
        taps.remove (0);
    if (taps.size() >= 2)
    {
        const double avg = (taps.getLast() - taps.getFirst()) / (taps.size() - 1);
        engine.setBpm (std::round (600000.0 / avg) / 10.0);
        markDirty();
    }
}

//==============================================================================
juce::ValueTree Show::toTree() const
{
    juce::ValueTree t ("MIXAOVIVO_SHOW");
    t.setProperty ("version", 1, nullptr);
    t.setProperty ("name", showName, nullptr);
    t.setProperty ("notes", showNotes, nullptr);
    t.setProperty ("bpm", engine.getBpm(), nullptr);
    t.setProperty ("current", current, nullptr);
    t.setProperty ("midiChannel", midiChannel, nullptr);
    t.setProperty ("midiPc", midiPcEnabled, nullptr);
    t.setProperty ("safeBpm", safeBpm, nullptr);
    t.setProperty ("safeWindows", safeWindows, nullptr);
    t.setProperty ("safeHot", safeHot, nullptr);
    t.setProperty ("automix", engine.automixEnabled.load(), nullptr);

    juce::StringArray safe;
    for (auto s : recallSafe) safe.add (juce::String::toHexString ((int) s));
    t.setProperty ("safe", safe.joinIntoString (","), nullptr);

    // DUCKER / ANTI-MIC (valem para o show inteiro, não mudam com snapshot)
    juce::ValueTree live ("LIVETOOLS");
    live.setProperty ("duckOn", engine.duckerOn.load(), nullptr);
    live.setProperty ("duckDepth", engine.duckDepthDb.load(), nullptr);
    live.setProperty ("duckThresh", engine.duckThreshDb.load(), nullptr);
    live.setProperty ("duckRelease", engine.duckReleaseMs.load(), nullptr);
    live.setProperty ("duckHold", engine.duckHoldMs.load(), nullptr);
    live.setProperty ("afbSens", engine.afbSensitivity.load(), nullptr);
    live.setProperty ("afbMax", engine.afbMaxDepthDb.load(), nullptr);
    live.setProperty ("bandOn", engine.bandAutoOn.load(), nullptr);
    for (int i = 0; i < maxRacks; ++i)
    {
        auto& r = engine.getRack (i);
        juce::StringArray notches;
        for (int k = 0; k < 8; ++k)
            if (r.notchFreq[k].load() > 0.0f && r.notchGainDb[k].load() < -0.1f)
                notches.add (juce::String (r.notchFreq[k].load(), 1) + ":" + juce::String (r.notchGainDb[k].load(), 1));
        if (r.duckRole.load() == 0 && r.afbMode.load() == 0 && notches.isEmpty() && ! r.bandHasRef.load() && ! r.bandLock.load()) continue;
        juce::ValueTree rt ("R");
        rt.setProperty ("index", i, nullptr);
        rt.setProperty ("duck", r.duckRole.load(), nullptr);
        rt.setProperty ("afb", r.afbMode.load(), nullptr);
        rt.setProperty ("notches", notches.joinIntoString (","), nullptr);
        rt.setProperty ("bandLock", r.bandLock.load(), nullptr);
        if (r.bandHasRef.load())
        {
            BandAuto::Profile p;
            p.levelDb = r.bandRefLevelDb.load();
            for (int b = 0; b < BandAuto::numBands; ++b) p.toneDb[b] = r.bandRefTone[b].load();
            rt.setProperty ("bandRef", BandAuto::profileToString (p), nullptr);
        }
        live.appendChild (rt, nullptr);
    }
    t.appendChild (live, nullptr);

    juce::ValueTree cur ("CURRENT");
    for (int i = 0; i < maxRacks; ++i)
        if (engine.getRack (i).used.load())
            cur.appendChild (captureRack (i), nullptr);
    t.appendChild (cur, nullptr);

    juce::ValueTree snaps ("SNAPSHOTS");
    for (auto& s : snapshots) snaps.appendChild (s.toTree(), nullptr);
    t.appendChild (snaps, nullptr);

    juce::StringArray hot;
    for (auto& h : hotPlugins) hot.add (juce::String (h.rack) + ":" + juce::String (h.slot));
    t.setProperty ("hot", hot.joinIntoString (","), nullptr);

    juce::ValueTree keys ("KEYS");
    for (auto& k : userKeys)
    {
        juce::ValueTree kt ("KEY");
        kt.setProperty ("action", (int) k.action, nullptr);
        kt.setProperty ("param", k.param, nullptr);
        kt.setProperty ("label", k.label, nullptr);
        kt.setProperty ("key", k.keyPress, nullptr);
        kt.setProperty ("midi", k.midi, nullptr);
        keys.appendChild (kt, nullptr);
    }
    t.appendChild (keys, nullptr);

    juce::StringArray pages;
    for (auto& p : customPages) for (auto r : p) pages.add (juce::String (r));
    t.setProperty ("pages", pages.joinIntoString (","), nullptr);

    juce::ValueTree lat ("LATENCY");
    for (auto& g : engine.latencyGroups)
    {
        juce::ValueTree gt ("GROUP");
        gt.setProperty ("amount", g.amount, nullptr);
        gt.setProperty ("units", g.units, nullptr);
        gt.setProperty ("on", g.on, nullptr);
        gt.setProperty ("auto", g.autoAlign, nullptr);
        gt.setProperty ("name", g.name, nullptr);
        lat.appendChild (gt, nullptr);
    }
    lat.setProperty ("shown", engine.latencyGroupsShown, nullptr);
    t.appendChild (lat, nullptr);

    juce::ValueTree links ("LINKS");
    for (auto& g : engine.linkGroups)
    {
        juce::ValueTree gt ("GROUP");
        gt.setProperty ("on", g.on, nullptr);
        gt.setProperty ("name", g.name, nullptr);
        gt.setProperty ("gain", g.gain, nullptr);
        gt.setProperty ("mute", g.mute, nullptr);
        gt.setProperty ("plugins", g.plugins, nullptr);
        links.appendChild (gt, nullptr);
    }
    links.setProperty ("shown", engine.linkGroupsShown, nullptr);
    t.appendChild (links, nullptr);
    return t;
}

void Show::fromTree (const juce::ValueTree& t)
{
    for (int i = 0; i < maxRacks; ++i)
        if (engine.getRack (i).used.load() || engine.getRack (i).countPlugins() > 0)
            engine.clearRack (i);

    showName = t.getProperty ("name", "Show").toString();
    showNotes = t.getProperty ("notes", {}).toString();
    engine.setBpm ((double) t.getProperty ("bpm", 120.0));
    midiChannel = (int) t.getProperty ("midiChannel", 0);
    midiPcEnabled = (bool) t.getProperty ("midiPc", true);
    safeBpm = (bool) t.getProperty ("safeBpm", false);
    safeWindows = (bool) t.getProperty ("safeWindows", false);
    safeHot = (bool) t.getProperty ("safeHot", false);
    engine.automixEnabled = (bool) t.getProperty ("automix", true);

    juce::StringArray safe;
    safe.addTokens (t["safe"].toString(), ",", {});
    for (int i = 0; i < maxRacks; ++i)
        recallSafe[(size_t) i] = (juce::uint16) (i < safe.size() ? safe[i].getHexValue32() : 0);

    auto lat = t.getChildWithName ("LATENCY");
    for (int g = 0; g < numLatencyGroups; ++g)
    {
        auto gt = lat.getChild (g);
        engine.latencyGroups[g].amount = (float) gt.getProperty ("amount", 0.0f);
        engine.latencyGroups[g].units = (int) gt.getProperty ("units", 0);
        engine.latencyGroups[g].on = (bool) gt.getProperty ("on", true);
        engine.latencyGroups[g].autoAlign = (bool) gt.getProperty ("auto", true);
        engine.latencyGroups[g].name = gt.getProperty ("name", {}).toString();
    }
    engine.latencyGroupsShown = juce::jlimit (1, numLatencyGroups, (int) lat.getProperty ("shown", numLatencyGroups));
    auto links = t.getChildWithName ("LINKS");
    for (int g = 0; g < numLinkGroups; ++g)
    {
        auto gt = links.getChild (g);
        engine.linkGroups[g].on = (bool) gt.getProperty ("on", true);
        engine.linkGroups[g].name = gt.getProperty ("name", {}).toString();
        engine.linkGroups[g].gain = (bool) gt.getProperty ("gain", true);
        engine.linkGroups[g].mute = (bool) gt.getProperty ("mute", true);
        engine.linkGroups[g].plugins = (bool) gt.getProperty ("plugins", true);
    }
    engine.linkGroupsShown = juce::jlimit (1, numLinkGroups, (int) links.getProperty ("shown", numLinkGroups));

    lastError.clear();
    for (auto r : t.getChildWithName ("CURRENT"))
    {
        const int i = (int) r["index"];
        if (juce::isPositiveAndBelow (i, maxRacks))
            applyRack (i, r, ScopeItem::all, true);
    }

    {
        auto live = t.getChildWithName ("LIVETOOLS");
        engine.duckerOn = (bool) live.getProperty ("duckOn", false);
        engine.duckDepthDb = (float) live.getProperty ("duckDepth", -12.0f);
        engine.duckThreshDb = (float) live.getProperty ("duckThresh", -40.0f);
        engine.duckReleaseMs = (float) live.getProperty ("duckRelease", 600.0f);
        engine.duckHoldMs = (float) live.getProperty ("duckHold", 400.0f);
        engine.afbSensitivity = (int) live.getProperty ("afbSens", 1);
        engine.afbMaxDepthDb = (float) live.getProperty ("afbMax", -18.0f);
        engine.bandAutoOn = (bool) live.getProperty ("bandOn", false);
        engine.clearBandRefs();
        for (int i = 0; i < maxRacks; ++i)
        {
            auto& r = engine.getRack (i);
            r.duckRole = 0; r.afbMode = 0; r.solo = false; r.bandLock = false;
            engine.clearNotches (i);
        }
        for (auto rt : live)
        {
            const int i = (int) rt["index"];
            if (! juce::isPositiveAndBelow (i, maxRacks)) continue;
            auto& r = engine.getRack (i);
            r.duckRole = juce::jlimit (0, 2, (int) rt["duck"]);
            r.afbMode = juce::jlimit (0, 2, (int) rt["afb"]);
            r.bandLock = (bool) rt.getProperty ("bandLock", false);
            BandAuto::Profile p;
            if (BandAuto::profileFromString (rt["bandRef"].toString(), p))
            {
                r.bandRefLevelDb = p.levelDb;
                for (int b = 0; b < BandAuto::numBands; ++b) r.bandRefTone[b] = p.toneDb[b];
                r.bandHasRef = true;
            }
            juce::StringArray notches;
            notches.addTokens (rt["notches"].toString(), ",", {});
            for (int k = 0; k < juce::jmin (8, notches.size()); ++k)
            {
                r.notchFreq[k] = notches[k].upToFirstOccurrenceOf (":", false, false).getFloatValue();
                r.notchGainDb[k] = juce::jlimit (-30.0f, 0.0f, notches[k].fromFirstOccurrenceOf (":", false, false).getFloatValue());
            }
        }
    }

    snapshots.clear();
    for (auto s : t.getChildWithName ("SNAPSHOTS"))
        snapshots.push_back (Snapshot::fromTree (s));
    current = juce::jmin ((int) t.getProperty ("current", -1), (int) snapshots.size() - 1);

    juce::StringArray hot;
    hot.addTokens (t["hot"].toString(), ",", {});
    for (int i = 0; i < 12; ++i)
    {
        hotPlugins[(size_t) i] = {};
        if (i < hot.size())
        {
            hotPlugins[(size_t) i].rack = hot[i].upToFirstOccurrenceOf (":", false, false).getIntValue();
            hotPlugins[(size_t) i].slot = hot[i].fromFirstOccurrenceOf (":", false, false).getIntValue();
        }
    }

    auto keys = t.getChildWithName ("KEYS");
    if (keys.isValid())
        for (int i = 0; i < 16; ++i)
        {
            auto kt = keys.getChild (i);
            auto& k = userKeys[(size_t) i];
            k.action = (KeyAction) (int) kt.getProperty ("action", 0);
            k.param = (int) kt.getProperty ("param", 0);
            k.label = kt["label"].toString();
            k.keyPress = kt["key"].toString();
            k.midi = (int) kt.getProperty ("midi", -1);
        }

    juce::StringArray pages;
    pages.addTokens (t["pages"].toString(), ",", {});
    if (pages.size() == 64)
        for (int i = 0; i < 64; ++i)
            customPages[(size_t) (i / 16)][(size_t) (i % 16)] = pages[i].getIntValue();

    engine.updateDelays();
    undoStack.clear();
    edited = false;
    ignoreDirtyUntil = juce::Time::getMillisecondCounter() + 1500;
    sendChangeMessage();
}

bool Show::saveTo (const juce::File& f)
{
    auto xml = toTree().createXml();
    if (xml == nullptr || ! xml->writeTo (f))
    {
        lastError = "Não foi possível salvar "_t + f.getFullPathName();
        return false;
    }
    if (f.getParentDirectory() != autosaveFolder())
    {
        showFile = f;
        showName = f.getFileNameWithoutExtension();
    }
    return true;
}

bool Show::loadFrom (const juce::File& f)
{
    auto xml = juce::parseXML (f);
    if (xml == nullptr || ! xml->hasTagName ("MIXAOVIVO_SHOW"))
    {
        lastError = "Arquivo de show inválido: "_t + f.getFileName();
        return false;
    }
    fromTree (juce::ValueTree::fromXml (*xml));
    if (f.getParentDirectory() != autosaveFolder() && f.getParentDirectory() != autosaveFolder().getChildFile ("Historico"))
    {
        showFile = f;
        showName = f.getFileNameWithoutExtension();
    }
    dirty = true;
    return true;
}

void Show::newShow()
{
    pushUndo();
    for (int i = 0; i < maxRacks; ++i)
        engine.clearRack (i);
    snapshots.clear();
    current = -1;
    recallSafe.fill (0);
    hotPlugins.fill ({});
    showName = "Novo show";
    showNotes.clear();
    for (auto& g : engine.latencyGroups) g = {};
    for (auto& g : engine.linkGroups) g = {};
    engine.latencyGroupsShown = numLatencyGroups;
    engine.linkGroupsShown = numLinkGroups;
    engine.updateDelays();
    engine.duckerOn = false;
    engine.bandAutoOn = false;
    for (int i = 0; i < maxRacks; ++i) engine.clearLiveTools (i);
    showFile = juce::File();
    edited = false;
    markDirty();
}

juce::File Show::autosaveFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
   #if JUCE_MAC
               .getChildFile ("Application Support")
   #endif
               .getChildFile ("MixAoVivo").getChildFile ("Autosave");
}

juce::Array<juce::File> Show::getHistory() const
{
    auto files = autosaveFolder().getChildFile ("Historico").findChildFiles (juce::File::findFiles, false, "*.mavshow");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getLastModificationTime() > b.getLastModificationTime(); });
    return files;
}

//==============================================================================
void Show::syncLinkedPlugins()
{
    const bool ignore = juce::Time::getMillisecondCounter() < ignoreDirtyUntil;

    for (int i = 0; i < maxRacks; ++i)
    {
        auto& r = engine.getRack (i);
        for (int s = 0; s < slotsPerRack; ++s)
        {
            auto* slot = r.owned[s].get();
            if (slot == nullptr || ! slot->paramsDirty.exchange (false))
                continue;
            if (ignore)
                continue;

            if (! edited) { edited = true; sendChangeMessage(); }
            dirty = true;

            if (r.linkGroup <= 0)
                continue;

            const auto id = slot->description.createIdentifierString();
            const auto& params = slot->instance->getParameters();
            for (auto peer : linkedRacks (i, LinkWhat::Plugins))
            {
                if (peer == i) continue;
                auto* ps = engine.getSlot (peer, s);
                if (ps == nullptr || ps->description.createIdentifierString() != id)
                    continue;
                const auto& pp = ps->instance->getParameters();
                for (int k = 0; k < juce::jmin (params.size(), pp.size()); ++k)
                {
                    const float v = params[k]->getValue();
                    if (std::abs (pp[k]->getValue() - v) > 1.0e-6f)
                        pp[k]->setValue (v);
                }
                ps->paramsDirty = false;
            }
        }
    }
}

void Show::timerCallback()
{
    syncLinkedPlugins();

    // Salvamento automático: 3 s depois da última mudança; histórico a cada 5 min
    if ((dirty || pendingHistory) && autosaveEnabled && ++autosaveTicks >= 90)
    {
        autosaveTicks = 0;
        dirty = false;
        auto folder = autosaveFolder();
        folder.createDirectory();
        saveTo (folder.getChildFile ("atual.mavshow"));

        if ((historyMinutes > 0 && historyTicks <= 0) || pendingHistory)
        {
            pendingHistory = false;
            historyTicks = juce::jmax (1, historyMinutes) * 1818; // N min (a 33 ms)
            auto hist = folder.getChildFile ("Historico");
            hist.createDirectory();
            folder.getChildFile ("atual.mavshow")
                  .copyFileTo (hist.getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S") + ".mavshow"));
            auto files = getHistory();
            for (int i = 50; i < files.size(); ++i)
                files[i].deleteFile();
        }
    }
    if (historyTicks > 0) --historyTicks;
}

} // namespace mav
