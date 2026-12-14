// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Common/Text.h"
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace mav
{

enum class TrackKind { Channel, AuxIn, Bus, Return, Main, Other };

inline TrackKind kindFromString (const juce::String& s)
{
    const auto k = s.trim().toLowerCase();
    if (k == "canal")   return TrackKind::Channel;
    if (k == "aux")     return TrackKind::AuxIn;
    if (k == "bus")     return TrackKind::Bus;
    if (k == "retorno") return TrackKind::Return;
    if (k == "main")    return TrackKind::Main;
    return TrackKind::Other;
}

struct ChannelDef
{
    juce::String name;
    TrackKind kind = TrackKind::Channel;
    juce::String address; // endereço OSC base na mesa (ex. "/ch/01"), vazio se não suportado
};

struct ConsoleProfile
{
    juce::String id, manufacturer, model, protocol, notes;
    juce::StringArray detect;
    bool isConsole = false;
    int oscPort = 0;
    std::vector<ChannelDef> inputs;     // índice = canal físico do driver
    juce::StringArray outputs;          // índice = saída física do driver
    bool fromUserFolder = false;

    juce::String getDisplayName() const  { return manufacturer + " " + model; }
    bool supportsNameFetch() const       { return protocol == "x32-osc" && oscPort > 0; }
};

class ProfileLibrary
{
public:
    void loadAll();

    const std::vector<ConsoleProfile>& getAll() const noexcept { return profiles; }
    const ConsoleProfile* findById (const juce::String& id) const;
    const ConsoleProfile* detectForDevice (const juce::String& deviceName) const;

    static juce::File getUserFolder();

private:
    void loadFromJson (const juce::String& json, bool fromUser);
    std::vector<ConsoleProfile> profiles;
};

} // namespace mav
