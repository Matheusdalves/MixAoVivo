// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "PhoneRemote.h"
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
static void sendResponse (juce::StreamingSocket& s, int code, const char* type, const void* body, size_t size)
{
    const char* status = code == 200 ? "200 OK" : code == 403 ? "403 Forbidden" : "404 Not Found";
    juce::String head;
    head << "HTTP/1.1 " << status << "\r\n"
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
        juce::String json;
        { const juce::ScopedLock sl (lock); json = stateJson; }
        sendText (s, 200, "application/json; charset=utf-8", json);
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
    auto json = buildState();
    const juce::ScopedLock sl (lock);
    stateJson = std::move (json);
}

void PhoneRemote::refreshStateNow()
{
    auto json = buildState();
    const juce::ScopedLock sl (lock);
    stateJson = std::move (json);
}

static double r1 (float v) { return std::round ((double) v * 10.0) / 10.0; }

juce::String PhoneRemote::buildState() const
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
        racks.add (juce::var (o));
    }
    root->setProperty ("racks", racks);
    return juce::JSON::toString (rootVar, true);
}

//==============================================================================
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
    else return;

    host.refreshAll();
    timerCallback();   // o aparelho vê a mudança na próxima pergunta
}

} // namespace mav
