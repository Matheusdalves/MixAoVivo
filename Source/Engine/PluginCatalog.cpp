// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "PluginCatalog.h"
#include "AuInfo.h"
#include <map>

namespace mav
{

PluginCatalog::PluginCatalog (RackEngine& e, juce::PropertiesFile& s) : engine (e), settings (s)
{
    crashed.addLines (settings.getValue ("pluginCrashList"));
    crashed.removeEmptyStrings();

    // Se o app caiu enquanto abria um plugin, esse plugin fica marcado
    const auto pending = settings.getValue ("pluginLoading");
    if (pending.isNotEmpty())
    {
        crashed.addIfNotAlreadyThere (pending);
        settings.setValue ("pluginCrashList", crashed.joinIntoString ("\n"));
        settings.removeValue ("pluginLoading");
        settings.saveIfNeeded();
        juce::Logger::writeToLog ("Plugin marcado por ter derrubado o app: " + pending);
    }
}

juce::StringArray PluginCatalog::extraFolders() const
{
    juce::StringArray f;
    f.addLines (settings.getValue ("pluginFolders"));
    f.removeEmptyStrings();
    return f;
}

void PluginCatalog::setExtraFolders (const juce::StringArray& f)
{
    settings.setValue ("pluginFolders", f.joinIntoString ("\n"));
    scanned = false;
}

void PluginCatalog::refresh()
{
    entries.clear();
    const auto t0 = juce::Time::getMillisecondCounterHiRes();

    for (auto* fmt : engine.getFormatManager().getFormats())
    {
        auto paths = fmt->getDefaultLocationsToSearch();
        for (auto& f : extraFolders())
            paths.addIfNotAlreadyThere (juce::File (f));

        const auto ids = fmt->searchPathsForPlugins (paths, true, true);
        for (auto& id : ids)
        {
            Entry e;
            e.formatName = fmt->getName();
            e.identifier = id;
            e.crashedBefore = crashed.contains (id);

            const juce::File file (id);
            if (file.exists())
            {
                e.name = file.getFileNameWithoutExtension();
                // fabricante = subpasta dentro da pasta de plugins (ex.: VST3/FabFilter/...)
                for (int i = 0; i < paths.getNumPaths(); ++i)
                {
                    const auto root = paths[i];
                    if (file.isAChildOf (root))
                    {
                        const auto rel = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
                        if (rel.containsChar ('/'))
                            e.vendor = rel.upToFirstOccurrenceOf ("/", false, false);
                        break;
                    }
                }
            }
            else
            {
                // AU no Mac: nome e fabricante direto do sistema, sem abrir o plugin
                std::string n, v;
                if (mavAuNameAndVendor (id.toStdString(), n, v))
                {
                    e.name = juce::String::fromUTF8 (n.c_str());
                    e.vendor = juce::String::fromUTF8 (v.c_str());
                }
                if (e.name.isEmpty()) e.name = fmt->getNameOfPluginFromIdentifier (id);
            }

            // Já conhecido de antes? usa o fabricante real
            for (auto& d : engine.getKnownPlugins().getTypes())
                if (d.fileOrIdentifier == id)
                {
                    if (d.manufacturerName.isNotEmpty()) e.vendor = d.manufacturerName;
                    break;
                }

            juce::String rawCategory;
            for (auto& d : engine.getKnownPlugins().getTypes())
                if (d.fileOrIdentifier == id) { rawCategory = d.category; break; }

            {
                // moduleinfo.json do VST3: fabricante e tipo (EQ, Dynamics...) sem carregar nada
                auto info = file.getChildFile ("Contents/Resources/moduleinfo.json");
                if (info.existsAsFile())
                {
                    auto v = juce::JSON::parse (info);
                    if (e.vendor.isEmpty())
                        e.vendor = v.getProperty ("Factory Info", {}).getProperty ("Vendor", {}).toString();
                    if (auto* classes = v.getProperty ("Classes", {}).getArray())
                        for (auto& c : *classes)
                            if (c.getProperty ("Category", {}).toString() == "Audio Module Class")
                            {
                                if (auto* sub = c.getProperty ("Sub Categories", {}).getArray())
                                    for (auto& x : *sub) rawCategory << "|" << x.toString();
                                break;
                            }
                }
            }
            e.category = categoryFor (e.name, rawCategory, file.getFileName().startsWithIgnoreCase ("WaveShell"));
            entries.push_back (e);
        }
    }

    tidyUp();

    std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
    {
        const int c = a.vendor.compareIgnoreCase (b.vendor);
        return c != 0 ? c < 0 : a.name.compareIgnoreCase (b.name) < 0;
    });
    scanned = true;
    {
        std::map<juce::String, int> byVendor, byCat;
        for (auto& e : entries) { byVendor[e.vendor]++; byCat[e.category]++; }
        juce::String v, c;
        for (auto& [k, n] : byVendor) v << k << " " << n << "; ";
        for (auto& [k, n] : byCat) c << k << " " << n << "; ";
        juce::Logger::writeToLog ("Plugins por fabricante: " + v);
        juce::Logger::writeToLog ("Plugins por funcao: " + c);
    }
    juce::Logger::writeToLog ("Lista de plugins: " + juce::String ((int) entries.size()) + " arquivos em "
                              + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms");
}

const juce::StringArray& PluginCatalog::categoryOrder()
{
    static const juce::StringArray order { "EQ", "Compressor", "Gate / Expander", "De-esser", "Limiter", "Channel strip",
                                           "Reverb", "Delay", "Modulação"_t, "Saturação"_t, "Afinação / Pitch"_t,
                                           "Restauração / Ruído"_t, "Medidores"_t, "Utilitários"_t, "Instrumentos", "Pacotes (shell)", "Outros" };
    return order;
}

juce::String PluginCatalog::categoryFor (const juce::String& name, const juce::String& raw, bool isShell)
{
    if (isShell) return "Pacotes (shell)";
    const auto n = " " + name.toLowerCase().replaceCharacters ("-_()[].,", "        ") + " ";
    // palavra inteira (" c1 ") ou pedaço ("verb")
    auto any = [&n] (std::initializer_list<const char*> words, std::initializer_list<const char*> parts)
    {
        for (auto w : words) if (n.contains (" " + juce::String (w) + " ")) return true;
        for (auto p : parts) if (n.contains (p)) return true;
        return false;
    };
    // a ordem importa: o mais específico primeiro
    if (any ({ "vital", "xo", "serum", "omnisphere", "keyscape", "organ", "piano" },
             { "kontakt", "addictive drums", "addictive keys", "modo bass", "modo drum", "superior drummer", "ez drummer", "ezdrummer", "synth v", "fabfilter twin" })) return "Instrumentos";
    if (any ({ "tuner", "meter", "pazanalyzer", "wlm", "scope" }, { "analyz", "meter", "spectr", "loudness", "tuner" })) return "Medidores"_t;
    if (any ({ "ns1", "nls" }, { "noise", "denois", "deverb", "de verb", "clarity", "restor", "declick", "dehum", "x hum", "x click", "x crackle", "unveil" })) return "Restauração / Ruído"_t;
    if (any ({}, { "shaper", "transient", "smack attack", "trans x" })) return "Compressor";
    if (any ({ "ds", "esser", "pro ds" }, { "deesser", "de esser", "sibil", "deess" })) return "De-esser";
    if (any ({ "gate", "pro g" }, { "gate", "expander", "drumgate" })) return "Gate / Expander";
    if (any ({ "l1", "l2", "l3", "l4", "pro l" }, { "limit", "maximiz", "clipper", "clip " })) return "Limiter";
    if (any ({ "tune", "pitch" }, { "auto tune", "autotune", "melodyne", "graillon", "pitch", "harmoniz", "transpos", "octav", "formant", "waves tune" }))
        return name.containsIgnoreCase ("EQ") ? "EQ" : "Afinação / Pitch"_t;
    if (any ({ "strip", "channel", "console", "ssl", "neve" }, { "channel", "strip", "e channel", "mixhub", "scheps omni", "vocal chain", "console" })) return "Channel strip";
    if (any ({ "eq", "q1", "q2", "q3", "q4", "q6", "q8", "q10", "req", "geq", "peq", "filter", "bxq", "pro q", "simplon", "micro" },
             { "eq ", " eq", "eq2", "eq3", "eq4", "equal", "pultec", "puigtec", "shelf", "tilt", "eqp", "meq", "lowcut", "hipass", "highpass", "lowpass", "bandpass", "volcano" })) return "EQ";
    if (any ({ "c1", "c4", "c6", "mv2", "la2a", "1176", "dbx", "rcomp", "rvox", "axx", "pro c", "pro mb", "dyn" },
             { "comp", "dynamics", "leveler", "rider", "squeez", "mpress", "dc1a", "mjuc", "la 2a", "la 3a", "cla 2a", "cla 3a", "cla 76",
               "fairchild", "opto", "vca", "bus glue", "kramer pie" })) return "Compressor";
    if (any ({ "chorus", "mod" }, { "chorus", "flang", "phas", "tremol", "vibrat", "rotar", "modulat", "ensemble", "mondomod", "ubermod", "enigma" })) return "Modulação"_t;
    if (any ({ "echo", "adt", "timeless" }, { "delay", "echo", "doubler", "h delay", "dly", "timeless", "reel adt" })) return "Delay";
    if (any ({ "trueverb", "rverb", "hall", "pro r", "space" },
             { "verb", "plate", "chamber", "room", "spring", "shimmer", "supermassive", "abbey road reverb", "ambien", "convol" })) return "Reverb";
    if (any ({ "tape", "drive", "amp", "j37", "redd", "nls", "trash" },
             { "satur", "distor", "exciter", "fuzz", "overdrive", "harmonic", "saturn", "decapitator", "tube", "warm", "crush", "lofi", "lo fi",
               "rc 20", "retro color", "amp", "cab", "gtr" })) return "Saturação"_t;
    if (any ({ "s1", "pan", "gain", "trim", "mono", "imager", "utility" }, { "imager", "stereo", "width", "utility", "center", "phase", "polarity", "inphase", "panner", "trim" })) return "Utilitários"_t;

    // o que o próprio plugin declara (VST3: "Fx|EQ", "Fx|Dynamics"...)
    const auto r = raw.toLowerCase();
    if (r.contains ("instrument") || r.contains ("synth")) return "Instrumentos";
    if (r.contains ("eq") || r.contains ("filter")) return "EQ";
    if (r.contains ("dynamics")) return "Compressor";
    if (r.contains ("reverb")) return "Reverb";
    if (r.contains ("delay")) return "Delay";
    if (r.contains ("modulation")) return "Modulação"_t;
    if (r.contains ("distortion")) return "Saturação"_t;
    if (r.contains ("pitch")) return "Afinação / Pitch"_t;
    if (r.contains ("restoration")) return "Restauração / Ruído"_t;
    if (r.contains ("analyzer")) return "Medidores"_t;
    if (r.contains ("spatial") || r.contains ("tools") || r.contains ("surround")) return "Utilitários"_t;
    return "Outros";
}

/** Arruma a lista: junta o mesmo fabricante escrito de jeitos diferentes ("Valhalla DSP, LLC" / "ValhallaDSP"),
    dá fabricante ao VST3 sem pasta usando o AU de mesmo nome e esconde o AU quando já existe o VST3 (Mac). */
void PluginCatalog::tidyUp()
{
    auto key = [] (juce::String v)
    {
        v = v.trim();
        for (auto suf : { ", LLC", " LLC", ", Inc.", ", Inc", " Inc.", " Inc", " Ltd.", " Ltd", " GmbH", " s.r.o.", " AB", " Oy" })
            if (v.endsWithIgnoreCase (suf)) v = v.dropLastCharacters ((int) strlen (suf)).trim();
        return v.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789").toLowerCase();
    };
    auto nameKey = [] (const juce::String& n) { return n.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789").toLowerCase(); };

    for (auto& e : entries)
        if (e.vendor.isEmpty() && e.name.startsWithIgnoreCase ("WaveShell")) e.vendor = "Waves";

    // VST3 sem fabricante: usa o do AU de mesmo nome
    std::map<juce::String, juce::String> auVendor;
    for (auto& e : entries)
        if (e.formatName != "VST3" && e.vendor.isNotEmpty()) auVendor[nameKey (e.name)] = e.vendor;
    for (auto& e : entries)
        if (e.vendor.isEmpty())
        {
            auto it = auVendor.find (nameKey (e.name));
            if (it != auVendor.end()) e.vendor = it->second;
        }

    // um nome só por fabricante: o mais usado (no empate, o mais curto sem o "LLC/Inc")
    std::map<juce::String, std::map<juce::String, int>> spellings;
    for (auto& e : entries)
        if (e.vendor.isNotEmpty()) spellings[key (e.vendor)][e.vendor]++;
    std::map<juce::String, juce::String> display;
    for (auto& [k, m] : spellings)
    {
        juce::String best; int bestN = -1;
        for (auto& [v, n] : m)
            if (n > bestN || (n == bestN && v.length() < best.length())) { best = v; bestN = n; }
        for (auto suf : { ", LLC", ", Inc.", ", Inc" })
            if (best.endsWithIgnoreCase (suf)) best = best.dropLastCharacters ((int) strlen (suf)).trim();
        display[k] = best;
    }
    for (auto& e : entries)
        e.vendor = e.vendor.isEmpty() ? juce::String ("Outros") : display[key (e.vendor)];

    // AU repetido (mesmo fabricante e nome de um VST3): fica só o VST3
    std::map<juce::String, bool> hasVst3;
    for (auto& e : entries)
        if (e.formatName == "VST3") hasVst3[key (e.vendor) + "|" + nameKey (e.name)] = true;
    entries.erase (std::remove_if (entries.begin(), entries.end(), [&] (const Entry& e)
    {
        return e.formatName != "VST3" && hasVst3.count (key (e.vendor) + "|" + nameKey (e.name)) > 0;
    }), entries.end());
}

void PluginCatalog::beginRisky (const juce::String& id)
{
    settings.setValue ("pluginLoading", id);
    settings.saveIfNeeded();
}

void PluginCatalog::endRisky()
{
    settings.removeValue ("pluginLoading");
    settings.saveIfNeeded();
}

juce::Array<juce::PluginDescription> PluginCatalog::resolve (const Entry& e, juce::String& error)
{
    juce::Array<juce::PluginDescription> result;
    auto& known = engine.getKnownPlugins();

    for (auto& d : known.getTypes())
        if (d.fileOrIdentifier == e.identifier && ! d.isInstrument)
            result.add (d);

    // WaveShell lido por versão antiga, sem o código de 4 letras ("[QDZM]"): lê de novo uma vez
    const bool waveShell = juce::File (e.identifier).getFileName().startsWithIgnoreCase ("WaveShell");
    if (waveShell && ! result.isEmpty() && ! result.getReference (0).descriptiveName.trim().endsWithChar (']'))
    {
        for (auto& d : result) known.removeType (d);
        result.clear();
    }
    if (! result.isEmpty())
        return result;

    juce::AudioPluginFormat* fmt = nullptr;
    for (auto* f : engine.getFormatManager().getFormats())
        if (f->getName() == e.formatName) fmt = f;
    if (fmt == nullptr) { error = "Formato desconhecido"; return result; }

    // Lê o plugin num processo separado (o próprio Mix Ao Vivo com --describe): se o plugin
    // travar ao abrir, só esse processo cai, e o app avisa em vez de fechar.
    juce::OwnedArray<juce::PluginDescription> found;
    {
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("mav_describe", ".xml");
        juce::ChildProcess child;
        const juce::StringArray args { juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName(),
                                       "--describe=" + e.identifier, "--out=" + tmp.getFullPathName(),
                                       // WaveShell (Waves): centenas de plugins num arquivo só -> leitura rápida da lista
                                       juce::File (e.identifier).getFileName().startsWithIgnoreCase ("WaveShell") ? "--only=*" : "" };
        bool finished = false;
        juce::uint32 code = 1;
        if (child.start (args, 0))
        {
            finished = child.waitForProcessToFinish (60000);
            if (finished) code = child.getExitCode();
            else child.kill();
        }
        else
            code = 99;

        if (code == 0)
        {
            if (auto xml = juce::parseXML (tmp))
                for (auto* el : xml->getChildIterator())
                {
                    auto d = std::make_unique<juce::PluginDescription>();
                    if (d->loadFromXml (*el)) { known.addType (*d); found.add (d.release()); }
                }
        }
        tmp.deleteFile();
        if (code == 0 && ! found.isEmpty() && crashed.contains (e.identifier))
        {
            crashed.removeString (e.identifier);   // voltou a abrir (ex.: reinstalado)
            settings.setValue ("pluginCrashList", crashed.joinIntoString ("\n"));
        }

        if (code == 99)
        {
            // não conseguiu abrir o processo separado: lê aqui mesmo (com a marcação de risco)
            beginRisky (e.identifier);
            known.scanAndAddFile (e.identifier, true, found, *fmt);
            endRisky();
        }
        else if (! finished || (code != 0 && code != 2))
        {
            crashed.addIfNotAlreadyThere (e.identifier);
            settings.setValue ("pluginCrashList", crashed.joinIntoString ("\n"));
            settings.saveIfNeeded();
            juce::Logger::writeToLog ("Plugin travou ao ser lido (processo separado, código "_t + juce::String ((int) code) + "): " + e.identifier);
            error = finished ? "Este plugin travou ao ser aberto e foi bloqueado para não derrubar o Mix Ao Vivo.\n\n"_t
                               "Reinstale ou atualize o plugin pelo instalador do fabricante e tente de novo."_t
                             : "Este plugin demorou demais para abrir (mais de 60 s) e foi bloqueado."_t;
            return result;
        }
    }

    for (auto* d : found)
        if (! d->isInstrument)
            result.add (*d);

    if (found.isEmpty())        error = "O plugin não abriu (arquivo inválido ou incompatível)."_t;
    else if (result.isEmpty())  error = "Este arquivo só tem instrumentos (o rack usa efeitos)."_t;
    return result;
}

} // namespace mav
