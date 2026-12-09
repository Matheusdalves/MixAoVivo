#pragma once
#include <string>

/** Mac: nome e fabricante de um Audio Unit (identificador do JUCE) sem abrir o plugin. Nos outros sistemas devolve false. */
bool mavAuNameAndVendor (const std::string& identifier, std::string& name, std::string& vendor);
