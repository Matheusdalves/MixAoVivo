// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "PhoneRemote.h"
#include "PluginMirror.h"
#include <BinaryData.h>

namespace mav
{

static constexpr int firstPort = 8090, lastPort = 8099;

PhoneRemote::PhoneRemote (UIHost& h)
    : juce::Thread ("MixAoVivo controle remoto"), host (h)
{
    self = this;   // cria a referência fraca aqui (thread de mensagens)
    newToken();
}

PhoneRemote::~PhoneRemote()
{
    stop();
    masterReference.clear();
}

void PhoneRemote::newToken()
{
    juce::Random rnd;
    juce::String t;
    const char* chars = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < 8; ++i)
        t += chars[rnd.nextInt (31)];
    setToken (t);
}

void PhoneRemote::setToken (const juce::String& t)
{
    { const juce::ScopedLock sl (lock); token = t; }
    if (onStateChanged) onStateChanged();
}

bool PhoneRemote::start()
{
    if (isRunning()) return true;
    error.clear();
    for (int p = firstPort; p <= lastPort; ++p)
    {
        auto s = std::make_unique<juce::StreamingSocket>();
        if (s->createListener (p, {}))
        {
            listener = std::move (s);
            port = p;
            break;
        }
    }
    if (listener == nullptr)
    {
        error = "Não consegui abrir a porta "_t + juce::String (firstPort) + " a " + juce::String (lastPort) + " (outro programa usando?)";
        juce::Logger::writeToLog ("Controle remoto: " + error);
        if (onStateChanged) onStateChanged();
        return false;
    }
    startThread (juce::Thread::Priority::low);
    startTimerHz (10);
    juce::Logger::writeToLog ("Controle remoto ligado na porta " + juce::String (port) + ": " + getUrls().joinIntoString (" "));
    if (onStateChanged) onStateChanged();
    return true;
}

void PhoneRemote::stop()
{
    stopTimer();
    signalThreadShouldExit();
    stopThread (3000);
    pool.removeAllJobs (true, 3000);
    if (listener != nullptr)
    {
        listener->close();
        listener.reset();
        juce::Logger::writeToLog ("Controle remoto desligado");
    }
    if (onStateChanged) onStateChanged();
}

juce::StringArray PhoneRemote::getUrls() const
{
    juce::StringArray urls;
    const auto k = getToken();
    for (auto& a : juce::IPAddress::getAllAddresses (false))
    {
        const auto s = a.toString();
        if (s.startsWith ("127.") || s.startsWith ("169.254.") || s == "0.0.0.0") continue;
        if (s.upToFirstOccurrenceOf (".", false, false).getIntValue() >= 224) continue; // multicast/reservado: o celular não abre
        urls.add ("http://" + s + ":" + juce::String (port) + "/?k=" + k);
    }
    // redes de casa/show (192.168.x, 10.x, 172.16-31.x) primeiro
    std::stable_sort (urls.begin(), urls.end(), [] (const juce::String& a, const juce::String& b)
    {
        auto priv = [] (const juce::String& u) { return u.contains ("//192.168.") || u.contains ("//10.") || u.contains ("//172."); };
        return priv (a) && ! priv (b);
    });
    return urls;
}

int PhoneRemote::clientsActive() const
{
    const auto last = lastRequestMs.load();
    return (last != 0 && juce::Time::getMillisecondCounter() - last < 3000) ? 1 : 0;
}

bool PhoneRemote::fullActive() const
{
    const auto last = lastFullRequestMs.load();
    return last != 0 && juce::Time::getMillisecondCounter() - last < 3000;
}

//==============================================================================
void PhoneRemote::run()
{
    while (! threadShouldExit())
    {
        if (listener == nullptr) break;
        if (listener->waitUntilReady (true, 250) != 1) continue;
        std::shared_ptr<juce::StreamingSocket> s (listener->waitForNextConnection());
        if (s == nullptr || threadShouldExit()) continue;
        pool.addJob ([this, s] { handle (*s); s->close(); });
    }
}

//==============================================================================
static void sendResponse (juce::StreamingSocket& s, int code, const char* type, const void* body, size_t size,
                          const juce::String& extraHeaders = {})
{
    const char* status = code == 200 ? "200 OK" : code == 204 ? "204 No Content" : code == 403 ? "403 Forbidden"
                       : code == 503 ? "503 Service Unavailable" : "404 Not Found";
    juce::String head;
    head << "HTTP/1.1 " << status << "\r\n"
         << extraHeaders
         << "Content-Type: " << type << "\r\n"
         << "Content-Length: " << (juce::int64) size << "\r\n"
         << "Cache-Control: no-store\r\n"
         << "Connection: close\r\n\r\n";
    s.write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
    if (size > 0) s.write (body, (int) size);
}

static void sendText (juce::StreamingSocket& s, int code, const char* type, const juce::String& text)
{
    sendResponse (s, code, type, text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void PhoneRemote::handle (juce::StreamingSocket& s)
{
    // lê só o cabeçalho (o aparelho só faz GET)
    juce::MemoryBlock req;
    char buf[2048];
    for (int tries = 0; tries < 20 && req.getSize() < 16384; ++tries)
    {
        if (s.waitUntilReady (true, 2000) != 1) return;
        const int n = s.read (buf, (int) sizeof (buf), false);
        if (n <= 0) return;
        req.append (buf, (size_t) n);
        if (req.toString().contains ("\r\n\r\n")) break;
    }
    const auto text = req.toString();
    const auto firstLine = text.upToFirstOccurrenceOf ("\r\n", false, false);
    if (! firstLine.startsWith ("GET ")) { sendText (s, 404, "text/plain", "?"); return; }
    const auto target = firstLine.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
    const auto path = target.upToFirstOccurrenceOf ("?", false, false);

    juce::StringPairArray q;
    for (auto& kv : juce::StringArray::fromTokens (target.fromFirstOccurrenceOf ("?", false, false), "&", {}))
        if (kv.isNotEmpty())
            q.set (juce::URL::removeEscapeChars (kv.upToFirstOccurrenceOf ("=", false, false).replace ("+", " ")),
                   juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false).replace ("+", " ")));

    if (path == "/" || path == "/index.html")
    {
        sendResponse (s, 200, "text/html; charset=utf-8", BinaryData::remote_html, (size_t) BinaryData::remote_htmlSize);
        return;
    }
    if (path == "/completo" || path == "/completo/")
    {
        sendResponse (s, 200, "text/html; charset=utf-8", BinaryData::remote_full_html, (size_t) BinaryData::remote_full_htmlSize);
        return;
    }
    if (! path.startsWith ("/api/")) { sendText (s, 404, "text/plain", "?"); return; }

    if (q["k"] != getToken())
    {
        sendText (s, 403, "application/json", "{\"erro\":\"codigo\"}");
        return;
    }
    const bool first = clientsActive() == 0;
    lastRequestMs = juce::Time::getMillisecondCounter();
    if (first)
        juce::MessageManager::callAsync ([w = self] { if (auto* r = w.get()) { r->timerCallback(); if (r->onStateChanged) r->onStateChanged(); } });

    if (path == "/api/state")
    {
        const bool full = q["full"] == "1";
        if (full)
        {
            const bool firstFull = ! fullActive();
            lastFullRequestMs = juce::Time::getMillisecondCounter();
            if (firstFull)   // o estado completo só é montado enquanto alguém usa a tela completa
                juce::MessageManager::callAsync ([w = self] { if (auto* r = w.get()) r->timerCallback(); });
        }
        juce::String json;
        { const juce::ScopedLock sl (lock); json = full ? stateFullJson : stateJson; }
        sendText (s, 200, "application/json; charset=utf-8", json);
        return;
    }
    if (path == "/api/params")   // parâmetros de um plugin (tela RACK do aparelho), lidos na thread de mensagens
    {
        const int r = q["r"].getIntValue(), sl = q["s"].getIntValue();
        auto done = std::make_shared<juce::WaitableEvent>();
        auto result = std::make_shared<juce::String>();
        juce::MessageManager::callAsync ([w = self, r, sl, done, result]
        {
            if (auto* rem = w.get()) *result = rem->buildParams (r, sl);
            done->signal();
        });
        if (! done->wait (1500) || result->isEmpty()) { sendText (s, 404, "application/json", "{\"erro\":\"plugin\"}"); return; }
        sendText (s, 200, "application/json; charset=utf-8", *result);
        return;
    }
    if (path == "/api/plugview")   // espelho do plugin: foto da janela do plugin no PC (JPEG)
    {
        const int r = q["r"].getIntValue(), sl = q["s"].getIntValue();
        auto done = std::make_shared<juce::WaitableEvent>();
        auto img = std::make_shared<juce::Image>();
        auto state = std::make_shared<int> (0);   // 0 sem plugin, 1 abrindo / sem imagem, 2 ok
        juce::MessageManager::callAsync ([w = self, r, sl, done, img, state]
        {
            if (auto* rem = w.get())
                if (auto* ed = rem->host.remotePluginEditor (r, sl, true))
                {
                    *img = PluginMirror::grab (*ed);
                    *state = img->isValid() ? 2 : 1;
                }
            done->signal();
        });
        if (! done->wait (2000) || *state == 1) { sendText (s, 503, "application/json", "{\"erro\":\"imagem\"}"); return; }
        if (*state == 0) { sendText (s, 404, "application/json", "{\"erro\":\"plugin\"}"); return; }
        const auto sig = PluginMirror::signature (*img);   // aqui, fora da thread de mensagens
        const auto extra = "X-Frame: " + sig + "\r\nAccess-Control-Expose-Headers: X-Frame\r\n";
        if (sig == q["h"]) { sendResponse (s, 204, "image/jpeg", nullptr, 0, extra); return; }
        const auto jpg = PluginMirror::toJpeg (*img);
        sendResponse (s, 200, "image/jpeg", jpg.getData(), jpg.getSize(), extra);
        return;
    }
    if (path == "/api/cmd")
    {
        juce::MessageManager::callAsync ([w = self, q] { if (auto* r = w.get()) r->command (q); });
        sendText (s, 200, "application/json", "{\"ok\":true}");
        return;
    }
    sendText (s, 404, "text/plain", "?");
}

//==============================================================================
void PhoneRemote::timerCallback()
{
    const int active = clientsActive();
    if (active != wasActive) { wasActive = active; if (onStateChanged) onStateChanged(); }
    if (pendingRefresh) { pendingRefresh = false; host.refreshAll(); }
    if (active == 0) return;   // ninguém olhando: não gasta nada
    const bool full = fullActive();
    auto json = buildState (false);
    auto fullJson = full ? buildState (true) : juce::String ("{}");
    const juce::ScopedLock sl (lock);
    stateJson = std::move (json);
    if (full) stateFullJson = std::move (fullJson);
}

void PhoneRemote::refreshStateNow()
{
    auto json = buildState (false);
    auto fullJson = buildState (true);
    const juce::ScopedLock sl (lock);
    stateJson = std::move (json);
    stateFullJson = std::move (fullJson);
}

static double r1 (float v) { return std::round ((double) v * 10.0) / 10.0; }

static juce::String ioLabel (IOSel s, bool input)
{
    return s.isValid() ? juce::String (input ? "In " : "Out ") + s.toString() : juce::String ("---");
}

juce::String PhoneRemote::buildState (bool full) const
{
    auto& e = host.engine;
    auto& show = host.show;
    auto* root = new juce::DynamicObject();
    juce::var rootVar (root);

    root->setProperty ("show", show.showName);
    root->setProperty ("locked", host.isLocked());
    root->setProperty ("recallLocked", show.recallLocked);
    root->setProperty ("snap", show.current);
    root->setProperty ("edited", show.edited);
    juce::Array<juce::var> snaps;
    for (auto& sn : show.snapshots) snaps.add (sn.name);
    root->setProperty ("snaps", snaps);

    root->setProperty ("bandOn", e.bandAutoOn.load());
    root->setProperty ("bandLearn", e.bandLearn.load());
    root->setProperty ("learnSec", (int) e.bandLearnSeconds.load());
    root->setProperty ("bandRefs", e.countBandRefs());
    root->setProperty ("soloAny", e.anySolo());
    if (full)
    {
        root->setProperty ("full", true);
        root->setProperty ("bpm", std::round (e.getBpm() * 10.0) / 10.0);
        root->setProperty ("canUndo", show.canUndo());
        root->setProperty ("sel", host.selectedRack);
        root->setProperty ("clip", show.hasRackClipboard() ? show.rackClipboardSource() : -1);
        root->setProperty ("clipName", show.hasRackClipboard() ? show.rackClipboard["name"].toString() : juce::String());
        root->setProperty ("notes", juce::isPositiveAndBelow (show.current, (int) show.snapshots.size())
                                        ? show.snapshots[(size_t) show.current].notes : juce::String());
    }

    // medidores: as páginas OVERVIEW/RACK zeram o pico quando desenham; nas outras páginas quem zera é o remoto
    const auto page = host.getPage();
    const bool uiReadsMeters = page == Page::Overview1 || page == Page::Overview2 || page == Page::Rack;

    juce::Array<juce::var> racks;
    for (int i = 0; i < host.rackCount(); ++i)
    {
        auto& r = e.getRack (i);
        if (! r.used.load()) continue;
        auto* o = new juce::DynamicObject();
        o->setProperty ("i", i);
        o->setProperty ("n", r.name.isNotEmpty() ? r.name : "Rack " + juce::String (i + 1));
        o->setProperty ("c", "#" + r.colour.toDisplayString (false));
        o->setProperty ("in", r1 (r.inGainDb.load()));
        o->setProperty ("out", r1 (r.outGainDb.load()));
        o->setProperty ("m", r.mute.load());
        o->setProperty ("on", r.on.load());
        o->setProperty ("s", r.solo.load());
        o->setProperty ("bl", r.bandLock.load());
        o->setProperty ("br", r.bandHasRef.load());
        o->setProperty ("ba", r.bandActive.load());
        o->setProperty ("bg", r1 (r.bandGainDb.load()));
        float pk = 0.0f;
        for (int c = 0; c < 2; ++c)
            pk = juce::jmax (pk, uiReadsMeters ? r.outPeak[c].load() : r.outPeak[c].exchange (0.0f));
        o->setProperty ("pk", r1 (juce::Decibels::gainToDecibels (pk, -90.0f)));
        if (full)
        {
            float ipk = 0.0f;
            for (int c = 0; c < 2; ++c)
                ipk = juce::jmax (ipk, uiReadsMeters ? r.inPeak[c].load() : r.inPeak[c].exchange (0.0f));
            o->setProperty ("ipk", r1 (juce::Decibels::gainToDecibels (ipk, -90.0f)));
            const bool b = r.useInB.load();
            o->setProperty ("ib", b);
            o->setProperty ("il", ioLabel (b ? r.getInB() : r.getInA(), true));
            o->setProperty ("ol", ioLabel (r.getOutA(), false) + (r.outBOn.load() ? " + " + ioLabel (r.getOutB(), false) : juce::String()));
            o->setProperty ("am", r.automixOn.load());
            o->setProperty ("amm", r.automixMode.load());
            o->setProperty ("dk", r.duckRole.load());
            o->setProperty ("af", r.afbMode.load());
            o->setProperty ("lg", r.latencyGroup);
            o->setProperty ("kg", r.linkGroup);
            juce::Array<juce::var> plugs;   // 8 slots: "" = vazio; byp: 1 = em bypass
            juce::Array<juce::var> byp;
            for (int k = 0; k < slotsPerRack; ++k)
            {
                auto* sl = r.owned[k].get();
                plugs.add (sl != nullptr ? sl->getName() : juce::String());
                byp.add (sl != nullptr && sl->bypassed.load() ? 1 : 0);
            }
            o->setProperty ("p", plugs);
            o->setProperty ("pb", byp);
        }
        racks.add (juce::var (o));
    }
    root->setProperty ("racks", racks);
    return juce::JSON::toString (rootVar, true);
}

//==============================================================================
juce::String PhoneRemote::buildParams (int rack, int slot) const
{
    if (! juce::isPositiveAndBelow (rack, maxRacks) || ! juce::isPositiveAndBelow (slot, slotsPerRack)) return {};
    auto* sl = host.engine.getRack (rack).owned[slot].get();
    if (sl == nullptr || sl->instance == nullptr) return {};

    auto* root = new juce::DynamicObject();
    juce::var rootVar (root);
    root->setProperty ("r", rack);
    root->setProperty ("s", slot);
    root->setProperty ("n", sl->getName());
    root->setProperty ("b", sl->bypassed.load());
    juce::Array<juce::var> list;
    const auto& ps = sl->instance->getParameters();
    for (int k = 0; k < ps.size() && list.size() < 400; ++k)
    {
        auto* p = ps[k];
        const auto name = p->getName (40);
        if (name.isEmpty() || name.startsWithIgnoreCase ("MIDI CC") || ! p->isAutomatable()) continue;   // VST3 traz centenas de "MIDI CC"
        auto* o = new juce::DynamicObject();
        o->setProperty ("i", k);
        o->setProperty ("n", name);
        o->setProperty ("v", std::round ((double) p->getValue() * 10000.0) / 10000.0);
        o->setProperty ("t", (p->getCurrentValueAsText() + " " + p->getLabel()).trim().substring (0, 24));
        const int steps = p->isBoolean() ? 2 : p->getNumSteps();
        if (steps > 1 && steps <= 64) o->setProperty ("st", steps);
        list.add (juce::var (o));
    }
    root->setProperty ("p", list);
    return juce::JSON::toString (rootVar, true);
}

void PhoneRemote::command (const juce::StringPairArray& q)
{
    auto& e = host.engine;
    auto& show = host.show;
    const auto a = q["a"];
    const int rack = q["r"].getIntValue();
    const auto v = q["v"];
    const bool validRack = juce::isPositiveAndBelow (rack, host.rackCount()) && e.getRack (rack).used.load();
    const bool locked = host.isLocked();

    if (a == "solo" && validRack)       // SOLO não é bloqueado pelo LOCK (igual à tela)
    {
        auto& r = e.getRack (rack);
        const bool on = ! r.solo.load();
        if (q["add"] != "1") e.clearSolo();
        r.solo = on;
    }
    else if (a == "soloclear")          e.clearSolo();
    else if (a == "plugopen")           host.remotePluginEditor (rack, q["s"].getIntValue(), true);   // espelho: abre no PC
    else if (a == "plugclose")          host.remotePluginClose (rack, q["s"].getIntValue());
    else if (a == "recall" || a == "next" || a == "prev")
    {
        if (locked || show.recallLocked) return;
        if (a == "next") show.recallNext();
        else if (a == "prev") show.recallPrevious();
        else show.recall (v.getIntValue());
        host.selectedSnapshot = show.current;
    }
    else if (locked) return;           // daqui para baixo: edição (respeita o LOCK do PC)
    else if ((a == "out" || a == "in") && validRack)
    {
        if (a == "out") show.setOutGain (rack, v.getFloatValue());
        else            show.setInGain (rack, v.getFloatValue());
        pendingRefresh = true;   // fader arrastando: a tela do PC atualiza 10x por segundo, não a cada toque
        return;
    }
    else if (a == "mute" && validRack)  show.setMute (rack, v == "1");
    else if (a == "on" && validRack)    show.setOn (rack, v == "1");
    else if (a == "block" && validRack) { e.getRack (rack).bandLock = v == "1"; show.markDirty(); }
    else if (a == "band")               { e.bandAutoOn = v == "1"; show.markDirty(); }
    else if (a == "learn")
    {
        if (e.bandLearn.load() != 0) e.bandLearn = 2;                    // CONCLUIR
        else { e.bandLearnSeconds = 0.0f; e.bandLearn = 1; }
    }
    // ---- tela completa (iPad / computador) ----
    else if (a == "bypass" && validRack)
    {
        const int slot = q["s"].getIntValue();
        if (! juce::isPositiveAndBelow (slot, slotsPerRack) || e.getRack (rack).owned[slot] == nullptr) return;
        show.setBypass (rack, slot, v == "1");
    }
    else if (a == "automix" && validRack)
    {
        auto& r = e.getRack (rack);
        show.setAutomix (rack, v == "1", r.automixMode.load(), r.automixWeightDb.load());
    }
    else if (a == "ammode" && validRack)
    {
        auto& r = e.getRack (rack);
        show.setAutomix (rack, r.automixOn.load(), juce::jlimit (0, 2, v.getIntValue()), r.automixWeightDb.load());
    }
    else if (a == "duck" && validRack)  { e.getRack (rack).duckRole = juce::jlimit (0, 2, v.getIntValue()); show.markDirty(); }
    else if (a == "afb" && validRack)   { e.getRack (rack).afbMode = juce::jlimit (0, 2, v.getIntValue()); show.markDirty(); }
    else if (a == "rename" && validRack)
    {
        const auto n = q["n"].trim().substring (0, 40);
        if (n.isEmpty()) return;
        show.setRackName (rack, n);
    }
    else if (a == "colour" && validRack) show.setRackColour (rack, rackPalette (v.getIntValue()));
    else if ((a == "latgroup" || a == "linkgroup") && validRack)
    {
        auto& r = e.getRack (rack);
        const int g = juce::jlimit (0, 16, v.getIntValue());
        if (a == "latgroup") { r.latencyGroup = g; e.updateDelays(); }
        else r.linkGroup = g;
        show.markDirty();
    }
    else if (a == "copy" && validRack)  show.copyRackToClipboard (rack);
    else if (a == "paste" && validRack)
    {
        const auto items = (juce::uint32) v.getLargeIntValue() & CopyItem::all;
        if (! show.hasRackClipboard() || items == 0) return;
        show.pasteRack (rack, items);
    }
    else if (a == "clear" && validRack) { e.clearRack (rack); e.clearLiveTools (rack); show.touch(); }
    else if (a == "param" && validRack)   // ajuste de um parâmetro do plugin (igual a mexer na janela do plugin)
    {
        const int slot = q["s"].getIntValue(), k = q["p"].getIntValue();
        if (! juce::isPositiveAndBelow (slot, slotsPerRack)) return;
        auto* sl = e.getRack (rack).owned[slot].get();
        if (sl == nullptr || sl->instance == nullptr) return;
        const auto& ps = sl->instance->getParameters();
        if (! juce::isPositiveAndBelow (k, ps.size())) return;
        auto* p = ps[k];
        p->beginChangeGesture();
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v.getFloatValue()));
        p->endChangeGesture();
        return;   // o Show marca "editado" e copia para os racks do Link Group sozinho
    }
    else if (a == "pmouse")   // espelho do plugin: toque no aparelho vira mouse na janela do plugin
    {
        auto* ed = host.remotePluginEditor (rack, q["s"].getIntValue(), false);
        if (ed == nullptr) return;
        const auto t = q["t"];
        const int kind = t == "d" ? 0 : t == "m" ? 1 : t == "u" ? 2 : t == "w" ? 3 : -1;
        if (kind < 0) return;
        PluginMirror::mouse (*ed, kind, q["x"].getFloatValue(), q["y"].getFloatValue(), q["z"].getIntValue());
        return;
    }
    else if (a == "tap")                { show.tapTempo(); show.markDirty(); }
    else if (a == "bpm")                { e.setBpm (v.getDoubleValue()); show.markDirty(); }
    else if (a == "store" || a == "storenew" || a == "undo")
    {
        if (show.recallLocked) return;   // LOCK com SNAPSHOTS
        if (a == "undo") { if (! show.canUndo()) return; show.undo(); }
        else if (a == "store")
        {
            const int i = q.containsKey ("v") ? v.getIntValue() : show.current;
            if (! juce::isPositiveAndBelow (i, (int) show.snapshots.size())) return;
            show.store (i);
        }
        else
        {
            const auto n = q["n"].trim().substring (0, 60);
            show.storeNew (n.isNotEmpty() ? n : "Snapshot " + juce::String (show.snapshots.size() + 1));
        }
        host.selectedSnapshot = show.current;
    }
    else return;

    host.refreshAll();
    timerCallback();   // o aparelho vê a mudança na próxima pergunta
}

} // namespace mav
