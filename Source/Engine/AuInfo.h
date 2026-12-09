#pragma once
#include <string>

/** Mac: nome e fabricante de um Audio Unit (identificador do JUCE) sem abrir o plugin. Nos outros sistemas devolve false. */
bool mavAuNameAndVendor (const std::string& identifier, std::string& name, std::string& vendor);

/** Mac: resumo legível de um estado de Audio Unit (plist do ClassInfo): chaves, números e o começo dos dados em hex.
    Serve para diagnóstico no log. Nos outros sistemas devolve vazio. */
std::string mavAuStateSummary (const void* data, size_t size);
