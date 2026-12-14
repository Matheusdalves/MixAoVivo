// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "ConsoleProfile.h"
#include <BinaryData.h>

namespace mav
{

static juce::String applyTemplate (const juce::String& tpl, int n, int k)
{
    return tpl.replace ("{nn}", juce::String (n).paddedLeft ('0', 2))
              .replace ("{n}", juce::String (n))
              .replace ("{lr}", (k % 2 == 0) ? "L" : "R");
}

/** "1-32" -> {1, 32};  "5" -> {5, 5} */
static juce::Range<int> parseRange (const juce::String& s)
{
    const auto a = s.upToFirstOccurrenceOf ("-", false, false).trim().getIntValue();
    const auto b = s.contains ("-") ? s.fromFirstOccurrenceOf ("-", false, false).trim().getIntValue() : a;
    return { juce::jmax (1, a), juce::jmax (a, b) + 1 };
}

void ProfileLibrary::loadAll()
{
    profiles.clear();
    loadFromJson (juce::String::fromUTF8 (BinaryData::profiles_json, BinaryData::profiles_jsonSize), false);

    auto folder = getUserFolder();
    folder.createDirectory();
    for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.json"))
        loadFromJson (f.loadFileAsString(), true);

    // O genérico sempre por último
    std::stable_partition (profiles.begin(), profiles.end(), [] (const ConsoleProfile& p) { return p.id != "generico"; });
}

void ProfileLibrary::loadFromJson (const juce::String& json, bool fromUser)
{
    const auto root = juce::JSON::parse (json);
    auto* list = root["perfis"].getArray();
    if (list == nullptr)
        return;

    for (const auto& p : *list)
    {
        ConsoleProfile prof;
        prof.id = p["id"].toString();
        if (prof.id.isEmpty())
            continue;

        prof.manufacturer = p["fabricante"].toString();
        prof.model = p["modelo"].toString();
        prof.protocol = p["protocolo"].toString();
        prof.notes = p["notas"].toString();
        prof.isConsole = (bool) p["mesa"];
        prof.oscPort = (int) p["portaOsc"];
        prof.fromUserFolder = fromUser;

        if (auto* det = p["deteccao"].getArray())
            for (const auto& d : *det)
                prof.detect.add (d.toString());

        if (auto* ins = p["entradas"].getArray())
            for (const auto& r : *ins)
            {
                const auto range = parseRange (r["canais"].toString());
                const int first = r.hasProperty ("inicio") ? (int) r["inicio"] : range.getStart();

                for (int ch = range.getStart(), k = 0; ch < range.getEnd(); ++ch, ++k)
                {
                    const int n = first + k;
                    if ((int) prof.inputs.size() < ch)
                        prof.inputs.resize ((size_t) ch);

                    auto& def = prof.inputs[(size_t) ch - 1];
                    def.name = applyTemplate (r["nome"].toString(), n, k);
                    def.kind = kindFromString (r["tipo"].toString());
                    def.address = applyTemplate (r["endereco"].toString(), n, k);
                }
            }

        if (auto* outs = p["saidas"].getArray())
            for (const auto& r : *outs)
            {
                const auto range = parseRange (r["canais"].toString());
                for (int ch = range.getStart(), k = 0; ch < range.getEnd(); ++ch, ++k)
                {
                    while (prof.outputs.size() < ch)
                        prof.outputs.add ({});
                    prof.outputs.set (ch - 1, applyTemplate (r["nome"].toString(), ch, k));
                }
            }

        // Perfil do usuário com o mesmo id substitui o embutido
        profiles.erase (std::remove_if (profiles.begin(), profiles.end(),
                                        [&] (const ConsoleProfile& e) { return e.id == prof.id; }),
                        profiles.end());
        profiles.push_back (std::move (prof));
    }
}

const ConsoleProfile* ProfileLibrary::findById (const juce::String& id) const
{
    for (auto& p : profiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

static bool nameMatches (const juce::String& deviceName, const juce::String& pattern)
{
    const auto dev = deviceName.toUpperCase();
    const auto pat = pattern.toUpperCase().trim();
    if (pat.isEmpty())
        return false;

    for (int pos = dev.indexOf (pat); pos >= 0; pos = dev.indexOf (pos + 1, pat))
    {
        // padrões curtos (ex. "TF") precisam estar isolados para não dar falso positivo
        if (pat.length() > 3)
            return true;

        const juce::juce_wchar before = pos > 0 ? dev[pos - 1] : (juce::juce_wchar) ' ';
        const juce::juce_wchar after = pos + pat.length() < dev.length() ? dev[pos + pat.length()] : (juce::juce_wchar) ' ';
        if (! juce::CharacterFunctions::isLetter (before) && ! juce::CharacterFunctions::isLetter (after))
            return true;
    }
    return false;
}

const ConsoleProfile* ProfileLibrary::detectForDevice (const juce::String& deviceName) const
{
    for (auto& p : profiles)
        for (auto& pattern : p.detect)
            if (nameMatches (deviceName, pattern))
                return &p;
    return nullptr;
}

juce::File ProfileLibrary::getUserFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("MixAoVivo").getChildFile ("Perfis");
}

} // namespace mav
