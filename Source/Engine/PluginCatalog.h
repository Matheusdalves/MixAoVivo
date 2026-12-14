// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "RackEngine.h"

namespace mav
{

/** Lista rápida de plugins: só lê as pastas, sem abrir nenhum plugin (não trava).
    O plugin só é aberto/verificado na hora em que é inserido num slot.
    Se um plugin derrubar o app ao carregar, ele fica marcado (⚠) na próxima abertura. */
class PluginCatalog
{
public:
    struct Entry
    {
        juce::String formatName, identifier, name, vendor, category;   // category: EQ, Compressor, Reverb...
        bool crashedBefore = false;
    };

    PluginCatalog (RackEngine&, juce::PropertiesFile&);

    void refresh();                                      // rápido: só lista arquivos
    const std::vector<Entry>& getEntries() { if (! scanned) refresh(); return entries; }
    bool isScanned() const { return scanned; }

    /** Abre o arquivo do plugin e devolve os tipos (efeitos) que ele contém.
        Guarda no KnownPluginList para a próxima vez ser instantâneo. */
    juce::Array<juce::PluginDescription> resolve (const Entry&, juce::String& error);

    /** Antes/depois de carregar: proteção contra plugin que derruba o app. */
    void beginRisky (const juce::String& identifier);
    void endRisky();
    bool hasCrashed (const juce::String& identifier) const { return crashed.contains (identifier); }

    /** Função do plugin pelo nome e pelo que ele declara; e a ordem em que as funções aparecem no menu. */
    static juce::String categoryFor (const juce::String& name, const juce::String& declared, bool isShell);
    static const juce::StringArray& categoryOrder();

    juce::StringArray extraFolders() const;
    void setExtraFolders (const juce::StringArray&);

private:
    void tidyUp();
    RackEngine& engine;
    juce::PropertiesFile& settings;
    std::vector<Entry> entries;
    juce::StringArray crashed;
    bool scanned = false;
};

} // namespace mav
