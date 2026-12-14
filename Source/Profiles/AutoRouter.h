// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "ConsoleProfile.h"
#include "Show/Show.h"

namespace mav
{

/** Auto-Route All Racks: lê a interface/mesa ativa + perfil e cria um rack por canal,
    já nomeado, colorido e com entrada N -> saída N (retorno da mesa). */
struct AutoRouter
{
    struct Result
    {
        int numRacks = 0;
        juce::String profileName;
    };

    static Result apply (Show& show, const ConsoleProfile* profile, bool keepPlugins);

    static juce::Colour colourForIndex (int index, TrackKind kind);
    static juce::Colour colourFromX32 (int x32ColourIndex);
};

} // namespace mav
