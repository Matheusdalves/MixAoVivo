#pragma once

#include <juce_core/juce_core.h>

namespace mav
{

/** Texto com acentos: "Sessão"_t vira juce::String lido como UTF-8 (funciona igual no Windows e no Mac). */
inline juce::String operator""_t (const char* text, size_t length)
{
    return juce::String::fromUTF8 (text, (int) length);
}

} // namespace mav
