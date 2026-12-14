// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "ConsoleRemote.h"

namespace mav
{

ConsoleRemote::ConsoleRemote()
{
    receiver.addListener (this);
}

ConsoleRemote::~ConsoleRemote()
{
    stopTimer();
    receiver.removeListener (this);
    disconnect();
}

void ConsoleRemote::disconnect()
{
    receiver.disconnect();
    sender.disconnect();
    socket.reset();
}

void ConsoleRemote::fetchChannelInfo (const juce::String& ip, int port,
                                      const juce::StringArray& addresses, Callback done)
{
    if (callback != nullptr)
        return;

    results.clear();
    consoleModel.clear();
    expected = 0;
    disconnect();

    socket = std::make_unique<juce::DatagramSocket> (false);
    if (! socket->bindToPort (0)
        || ! receiver.connectToSocket (*socket)
        || ! sender.connectToSocket (*socket, ip.trim(), port))
    {
        disconnect();
        done (false, "Não foi possível abrir a conexão de rede (UDP)."_t, {});
        return;
    }

    callback = std::move (done);
    sender.send (juce::OSCMessage ("/xinfo"));

    juce::StringArray unique;
    for (auto& a : addresses)
        if (a.isNotEmpty())
            unique.addIfNotAlreadyThere (a);

    for (auto& a : unique)
    {
        sender.send (juce::OSCMessage (juce::OSCAddressPattern (a + "/config/name")));
        sender.send (juce::OSCMessage (juce::OSCAddressPattern (a + "/config/color")));
    }

    expected = unique.size();
    startTimer (2000); // tempo máximo de espera pelas respostas
}

void ConsoleRemote::oscMessageReceived (const juce::OSCMessage& m)
{
    const auto addr = m.getAddressPattern().toString();

    if (addr == "/xinfo")
    {
        if (m.size() >= 3 && m[2].isString())
            consoleModel = m[2].getString();
        return;
    }

    if (m.size() < 1)
        return;

    if (addr.endsWith ("/config/name") && m[0].isString())
        results[addr.dropLastCharacters (12)].name = m[0].getString();
    else if (addr.endsWith ("/config/color") && m[0].isInt32())
        results[addr.dropLastCharacters (13)].colour = m[0].getInt32();

    // terminou cedo se já recebeu nome e cor de tudo
    if (expected > 0 && (int) results.size() >= expected)
    {
        bool complete = true;
        for (auto& [k, v] : results)
            complete = complete && v.colour >= 0;
        if (complete)
            finish();
    }
}

void ConsoleRemote::timerCallback()
{
    finish();
}

void ConsoleRemote::finish()
{
    stopTimer();
    auto cb = std::move (callback);
    callback = nullptr;
    disconnect();

    if (cb == nullptr)
        return;

    if (results.empty())
        cb (false, "A mesa não respondeu. Confira o IP, se o computador está na mesma rede e se a mesa está ligada."_t, results);
    else
        cb (true, (consoleModel.isNotEmpty() ? consoleModel + ": " : juce::String())
                      + juce::String ((int) results.size()) + " canais lidos da mesa.", results);
}

} // namespace mav
