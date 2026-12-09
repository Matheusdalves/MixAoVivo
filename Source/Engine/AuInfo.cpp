// Nome e fabricante de um Audio Unit sem abrir o plugin (só macOS).
// ATENÇÃO: sem acentos nos textos deste arquivo (ele não usa o JUCE, então o "_t" de scripts/fix_utf8.py não existe aqui).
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

std::string mavAuStateSummary (const void* bytes, size_t size)
{
    if (bytes == nullptr || size == 0) return "(vazio)";
    CFDataRef d = CFDataCreate (nullptr, (const UInt8*) bytes, (CFIndex) size);
    CFPropertyListRef pl = CFPropertyListCreateWithData (nullptr, d, kCFPropertyListImmutable, nullptr, nullptr);
    CFRelease (d);
    if (pl == nullptr) return "(nao e plist, " + std::to_string (size) + " bytes)";
    std::string out;
    if (CFGetTypeID (pl) == CFDictionaryGetTypeID())
    {
        auto dict = (CFDictionaryRef) pl;
        const CFIndex n = CFDictionaryGetCount (dict);
        std::vector<const void*> keys ((size_t) n), vals ((size_t) n);
        CFDictionaryGetKeysAndValues (dict, keys.data(), vals.data());
        for (CFIndex i = 0; i < n; ++i)
        {
            char k[256] = {};
            if (CFGetTypeID (keys[(size_t) i]) == CFStringGetTypeID())
                CFStringGetCString ((CFStringRef) keys[(size_t) i], k, sizeof (k), kCFStringEncodingUTF8);
            out += std::string (k) + "=";
            const void* v = vals[(size_t) i];
            const auto t = CFGetTypeID (v);
            if (t == CFDataGetTypeID())
            {
                const auto len = CFDataGetLength ((CFDataRef) v);
                const UInt8* p = CFDataGetBytePtr ((CFDataRef) v);
                out += "dados(" + std::to_string ((long long) len) + "):";
                static const char* hx = "0123456789abcdef";
                for (CFIndex j = 0; j < len && j < 64; ++j) { out += hx[p[j] >> 4]; out += hx[p[j] & 15]; }
                std::string txt;
                for (CFIndex j = 0; j < len && j < 96; ++j) txt += (p[j] >= 32 && p[j] < 127) ? (char) p[j] : '.';
                out += " [" + txt + "]";
            }
            else if (t == CFNumberGetTypeID())
            {
                long long x = 0;
                CFNumberGetValue ((CFNumberRef) v, kCFNumberLongLongType, &x);
                out += std::to_string (x);
            }
            else if (t == CFStringGetTypeID())
            {
                char b[256] = {};
                CFStringGetCString ((CFStringRef) v, b, sizeof (b), kCFStringEncodingUTF8);
                out += std::string ("\"") + b + "\"";
            }
            else out += "(tipo " + std::to_string ((long) t) + ")";
            out += "; ";
        }
    }
    else out = "(plist nao e dicionario)";
    CFRelease (pl);
    return out;
}

#else
bool mavAuNameAndVendor (const std::string&, std::string&, std::string&) { return false; }
std::string mavAuStateSummary (const void*, size_t) { return {}; }
#endif
