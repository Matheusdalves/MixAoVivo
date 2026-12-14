// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace mav
{

/** Leitura rápida de um arquivo VST3 com muitos plugins (ex.: WaveShell da Waves, com centenas):
    em vez de abrir cada plugin (o que o JUCE faz e leva vários minutos), só lê a lista de classes
    da fábrica e monta a descrição dos plugins pedidos (onlyNames). A descrição gerada é igual à do
    JUCE (mesmo nome e mesmos IDs), então o plugin abre normalmente depois. */
struct Vst3QuickList
{
    static bool list (const juce::File& file, const juce::StringArray& onlyNames, juce::OwnedArray<juce::PluginDescription>& out)
    {
       #if JUCE_WINDOWS
        juce::File dll = file;
        if (file.isDirectory())
            dll = file.getChildFile ("Contents").getChildFile ("x86_64-win").getChildFile (file.getFileName());
        juce::DynamicLibrary lib;
        if (! lib.open (dll.getFullPathName())) return false;

        using InitFn = bool (*)();
        if (auto* init = (InitFn) lib.getFunction ("InitDll")) init();

        using GetFactoryFn = IPluginFactory* (*)();
        auto* getFactory = (GetFactoryFn) lib.getFunction ("GetPluginFactory");
        if (getFactory == nullptr) return false;
        auto* factory = getFactory();
        if (factory == nullptr) return false;

        PFactoryInfo fi {};
        factory->getFactoryInfo (&fi);
        const juce::String vendor = juce::String (fi.vendor).trim();
        const int n = factory->countClasses();
        for (int i = 0; i < n; ++i)
        {
            PClassInfo info {};
            if (factory->getClassInfo (i, &info) != 0) continue;
            if (std::strcmp (info.category, "Audio Module Class") != 0) continue;
            const auto name = juce::String (info.name).trim();
            if (onlyNames.size() > 0 && ! onlyNames.contains (name, true)) continue;

            auto d = std::make_unique<juce::PluginDescription>();
            d->name = name;
            // Waves: o código de 4 letras que o SuperRack grava (ex.: QDZM = F6-RTA Mono) está embaralhado no ID
            // (caracteres 1, 6, 5 e 8). Fica guardado como "[QDZM]" para a importação achar o plugin pelo código.
            d->descriptiveName = vendor.containsIgnoreCase ("Waves") ? name + " [" + wavesCode (info.cid) + "]" : name;
            d->pluginFormatName = "VST3";
            d->fileOrIdentifier = file.getFullPathName();
            d->lastFileModTime = file.getLastModificationTime();
            d->lastInfoUpdateTime = juce::Time::getCurrentTime();
            d->manufacturerName = vendor;
            d->category = "Fx";
            d->version = {};
            d->isInstrument = false;
            d->numInputChannels = 2;
            d->numOutputChannels = 2;
            d->deprecatedUid = hashRange (info.cid);
            d->uniqueId = hashNormalised (info.cid);
            out.add (d.release());
        }
        factory->release();
        // não descarrega: alguns plugins não gostam de sair antes do processo terminar
        return true;
       #else
        juce::ignoreUnused (file, onlyNames, out);
        return false;
       #endif
    }

    static juce::String wavesCode (const char (&cid)[16])
    {
        const char c[4] = { cid[0], cid[5], cid[4], cid[7] };
        return juce::String (c, 4);
    }

    /** Código Waves guardado na descrição ("Nome [QDZM]"), ou vazio. */
    static juce::String wavesCodeOf (const juce::PluginDescription& d)
    {
        const auto s = d.descriptiveName.trim();
        if (s.endsWithChar (']') && s.length() >= 6 && s[s.length() - 6] == '[')
            return s.substring (s.length() - 5, s.length() - 1);
        return {};
    }

    // mesmo cálculo do JUCE (getHashForRange / getNormalisedTUID)
    static int hashRange (const char (&cid)[16])
    {
        juce::uint32 v = 0;
        for (auto c : cid) v = (v * 31) + (juce::uint32) c;   // char com sinal, como no JUCE
        return (int) v;
    }
    static int hashNormalised (const char (&cid)[16])
    {
        auto b = [&cid] (int i) { return (juce::uint32) (juce::uint8) cid[i]; };
        auto mk = [] (juce::uint32 a, juce::uint32 b2, juce::uint32 c, juce::uint32 d) { return (a << 24) | (b2 << 16) | (c << 8) | d; };
       #if JUCE_WINDOWS
        const juce::uint32 l[4] = { mk (b (3), b (2), b (1), b (0)), mk (b (5), b (4), b (7), b (6)),
                                    mk (b (8), b (9), b (10), b (11)), mk (b (12), b (13), b (14), b (15)) };
       #else
        const juce::uint32 l[4] = { mk (b (0), b (1), b (2), b (3)), mk (b (4), b (5), b (6), b (7)),
                                    mk (b (8), b (9), b (10), b (11)), mk (b (12), b (13), b (14), b (15)) };
       #endif
        juce::uint32 v = 0;
        for (auto x : l) v = (v * 31) + x;
        return (int) v;
    }

private:
    struct PFactoryInfo { char vendor[64]; char url[256]; char email[128]; juce::int32 flags; };
    struct PClassInfo   { char cid[16]; juce::int32 cardinality; char category[32]; char name[64]; };
    struct IPluginFactory
    {
        virtual juce::int32 queryInterface (const char*, void**) = 0;
        virtual juce::uint32 addRef() = 0;
        virtual juce::uint32 release() = 0;
        virtual juce::int32 getFactoryInfo (PFactoryInfo*) = 0;
        virtual juce::int32 countClasses() = 0;
        virtual juce::int32 getClassInfo (juce::int32, PClassInfo*) = 0;
        virtual juce::int32 createInstance (const char*, const char*, void**) = 0;
    };
};

} // namespace mav
