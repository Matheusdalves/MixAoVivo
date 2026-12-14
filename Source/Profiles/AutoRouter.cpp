// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "AutoRouter.h"

namespace mav
{

juce::Colour AutoRouter::colourForIndex (int index, TrackKind kind)
{
    switch (kind)
    {
        case TrackKind::AuxIn:  return juce::Colour (0xff9b6bd6);
        case TrackKind::Bus:    return juce::Colour (0xffe8803d);
        case TrackKind::Return: return juce::Colour (0xff2fb5a0);
        case TrackKind::Main:   return juce::Colour (0xff9aa3ad);
        case TrackKind::Channel:
        case TrackKind::Other:  break;
    }
    static const juce::uint32 palette[] = { 0xffe0393e, 0xffe8803d, 0xffe8c547, 0xff35c759,
                                            0xff1ea7e1, 0xff4f6fe0, 0xff9b6bd6, 0xffd96bb5 };
    return juce::Colour (palette[(index / 8) % 8]);
}

juce::Colour AutoRouter::colourFromX32 (int c)
{
    // X32/X Air: 0 OFF, 1 RD, 2 GN, 3 YE, 4 BL, 5 MG, 6 CY, 7 WH (8-15 = invertidas)
    static const juce::uint32 colours[] = { 0xff3a3f47, 0xffe0393e, 0xff35c759, 0xffe8c547,
                                            0xff4f6fe0, 0xffd96bb5, 0xff2fb5a0, 0xffdfe3e8 };
    return juce::Colour (colours[juce::jlimit (0, 7, c % 8)]);
}

AutoRouter::Result AutoRouter::apply (Show& show, const ConsoleProfile* profile, bool keepPlugins)
{
    Result result;
    auto& engine = show.engine;
    engine.enableAllChannels();

    auto* device = engine.getDeviceManager().getCurrentAudioDevice();
    if (device == nullptr)
        return result;

    const auto inNames = device->getInputChannelNames();
    const auto outNames = device->getOutputChannelNames();
    const int n = juce::jmin (maxRacks, inNames.size());

    for (int ch = 0; ch < maxRacks; ++ch)
    {
        auto& r = engine.getRack (ch);
        if (ch >= n)
        {
            if (! keepPlugins && r.used.load())
                engine.clearRack (ch);
            continue;
        }

        if (! keepPlugins)
            engine.clearRack (ch);

        const ChannelDef* def = (profile != nullptr && ch < (int) profile->inputs.size()
                                 && profile->inputs[(size_t) ch].name.isNotEmpty())
                                    ? &profile->inputs[(size_t) ch] : nullptr;

        r.name = def != nullptr ? def->name : (inNames[ch].isNotEmpty() ? inNames[ch] : "Input " + juce::String (ch + 1));
        r.colour = colourForIndex (ch, def != nullptr ? def->kind : TrackKind::Channel);
        IOSel in; in.channel = ch;
        IOSel out; out.channel = ch < outNames.size() ? ch : -1;
        const int before = r.numChannels();
        r.inA = in.encode();
        r.outA = out.encode();
        r.useInB = false;
        r.used = true;
        if (r.numChannels() != before)
            engine.refreshRackChannels (ch);
        ++result.numRacks;
    }

    // Páginas personalizadas seguem a ordem dos racks
    for (int pg = 0; pg < 4; ++pg)
        for (int i = 0; i < 16; ++i)
            show.customPages[(size_t) pg][(size_t) i] = pg * 16 + i;

    engine.updateDelays();
    result.profileName = profile != nullptr ? profile->getDisplayName() : juce::String ("Genérico"_t);
    show.markDirty();
    juce::Logger::writeToLog ("Auto-route: " + juce::String (result.numRacks) + " racks (" + result.profileName + ")");
    return result;
}

} // namespace mav
