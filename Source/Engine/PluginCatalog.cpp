#include "PluginCatalog.h"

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
                e.name = fmt->getNameOfPluginFromIdentifier (id); // AU no Mac: nome sem abrir o plugin

            // Já conhecido de antes? usa o fabricante real
            for (auto& d : engine.getKnownPlugins().getTypes())
                if (d.fileOrIdentifier == id)
                {
                    if (d.manufacturerName.isNotEmpty()) e.vendor = d.manufacturerName;
                    break;
                }

            if (e.vendor.isEmpty())
            {
                // tenta o moduleinfo.json do VST3 (dá o fabricante sem carregar nada)
                auto info = file.getChildFile ("Contents/Resources/moduleinfo.json");
                if (info.existsAsFile())
                {
                    auto v = juce::JSON::parse (info);
                    e.vendor = v.getProperty ("Factory Info", {}).getProperty ("Vendor", {}).toString();
                }
            }
            if (e.vendor.isEmpty()) e.vendor = "Outros";
            entries.push_back (e);
        }
    }

    std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
    {
        const int c = a.vendor.compareIgnoreCase (b.vendor);
        return c != 0 ? c < 0 : a.name.compareIgnoreCase (b.name) < 0;
    });
    scanned = true;
    juce::Logger::writeToLog ("Lista de plugins: " + juce::String ((int) entries.size()) + " arquivos em "
                              + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms");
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
