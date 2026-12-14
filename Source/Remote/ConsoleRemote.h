// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Common/Text.h"
#include <juce_osc/juce_osc.h>
#include <map>
#include <functional>

namespace mav
{

/** Conversa com a mesa pela rede (OSC) para buscar nome e cor dos canais.
    Funciona com Behringer X32 / Midas M32 (porta 10023) e X Air / MR (porta 10024).
    A mesa responde para a mesma porta de onde a pergunta saiu, por isso
    o envio e o recebimento compartilham o mesmo socket UDP. */
class ConsoleRemote : private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>,
                      private juce::Timer
{
public:
    struct ChannelInfo { juce::String name; int colour = -1; };
    using InfoMap = std::map<juce::String, ChannelInfo>; // endereço base -> info
    using Callback = std::function<void (bool ok, const juce::String& message, const InfoMap&)>;

    ConsoleRemote();
    ~ConsoleRemote() override;

    void fetchChannelInfo (const juce::String& ip, int port, const juce::StringArray& addresses, Callback done);
    bool isBusy() const noexcept { return callback != nullptr; }

private:
    void oscMessageReceived (const juce::OSCMessage&) override;
    void timerCallback() override;
    void finish();
    void disconnect();

    std::unique_ptr<juce::DatagramSocket> socket;
    juce::OSCSender sender;
    juce::OSCReceiver receiver { "MixAoVivo OSC" };
    InfoMap results;
    juce::String consoleModel;
    Callback callback;
    int expected = 0;
};

} // namespace mav
