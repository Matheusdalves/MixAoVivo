// Nome e fabricante de um Audio Unit sem abrir o plugin (só macOS).
// Arquivo separado e sem JUCE de propósito: os cabeçalhos da Apple têm nomes (Point, Component...)
// que brigam com os do JUCE.
#include "AuInfo.h"

#if defined (__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#include <vector>

namespace
{
    OSType toOSType (std::string s)
    {
        while (s.size() < 4) s += ' ';
        return ((OSType) (unsigned char) s[0] << 24) | ((OSType) (unsigned char) s[1] << 16)
             | ((OSType) (unsigned char) s[2] << 8)  |  (OSType) (unsigned char) s[3];
    }
}

bool mavAuNameAndVendor (const std::string& id, std::string& name, std::string& vendor)
{
    // identificador do JUCE: "AudioUnit:Effects/aufx,SUBT,MANU"
    const auto cut = id.find_last_of (":/");
    const std::string s = cut == std::string::npos ? id : id.substr (cut + 1);
    std::vector<std::string> t;
    size_t start = 0;
    for (;;)
    {
        const auto comma = s.find (',', start);
        t.push_back (s.substr (start, comma == std::string::npos ? std::string::npos : comma - start));
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (t.size() != 3) return false;

    AudioComponentDescription desc {};
    desc.componentType = toOSType (t[0]);
    desc.componentSubType = toOSType (t[1]);
    desc.componentManufacturer = toOSType (t[2]);
    AudioComponent comp = AudioComponentFindNext (nullptr, &desc);
    if (comp == nullptr) return false;

    CFStringRef cf = nullptr;
    if (AudioComponentCopyName (comp, &cf) != noErr || cf == nullptr) return false;
    char buf[1024] = {};
    const bool ok = CFStringGetCString (cf, buf, sizeof (buf), kCFStringEncodingUTF8);
    CFRelease (cf);
    if (! ok) return false;

    // o macOS devolve "Fabricante: Nome do plugin"
    const std::string full (buf);
    const auto colon = full.find (": ");
    if (colon != std::string::npos) { vendor = full.substr (0, colon); name = full.substr (colon + 2); }
    else                            { name = full; }
    return true;
}

#else
bool mavAuNameAndVendor (const std::string&, std::string&, std::string&) { return false; }
#endif
