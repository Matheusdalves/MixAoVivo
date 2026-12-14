// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Nome e fabricante de um Audio Unit sem abrir o plugin (só macOS).
// ATENÇÃO: sem acentos nos textos deste arquivo (ele não usa o JUCE, então o "_t" de scripts/fix_utf8.py não existe aqui).
// Arquivo separado e sem JUCE de propósito: os cabeçalhos da Apple têm nomes (Point, Component...)
// que brigam com os do JUCE.
#include "AuInfo.h"

#if defined (__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#include <vector>
#include <cstring>
#include <algorithm>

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

namespace
{
    CFDictionaryRef readDict (const void* bytes, size_t size)
    {
        if (bytes == nullptr || size == 0) return nullptr;
        CFDataRef d = CFDataCreate (nullptr, (const UInt8*) bytes, (CFIndex) size);
        CFPropertyListRef pl = CFPropertyListCreateWithData (nullptr, d, kCFPropertyListImmutable, nullptr, nullptr);
        CFRelease (d);
        if (pl != nullptr && CFGetTypeID (pl) != CFDictionaryGetTypeID()) { CFRelease (pl); pl = nullptr; }
        return (CFDictionaryRef) pl;
    }

    long findTag (const std::vector<unsigned char>& v, const char* tag)
    {
        const size_t n = std::strlen (tag);
        for (size_t i = 0; i + n <= v.size(); ++i)
            if (std::memcmp (v.data() + i, tag, n) == 0) return (long) i;
        return -1;
    }

    uint32_t rd32 (const std::vector<unsigned char>& v, size_t o, bool le)
    {
        if (o + 4 > v.size()) return 0;
        return le ? ((uint32_t) v[o] | (uint32_t) v[o + 1] << 8 | (uint32_t) v[o + 2] << 16 | (uint32_t) v[o + 3] << 24)
                  : ((uint32_t) v[o] << 24 | (uint32_t) v[o + 1] << 16 | (uint32_t) v[o + 2] << 8 | (uint32_t) v[o + 3]);
    }

    void wr32 (std::vector<unsigned char>& v, size_t o, uint32_t x, bool le)
    {
        if (o + 4 > v.size()) return;
        for (int i = 0; i < 4; ++i)
            v[o + (size_t) i] = (unsigned char) (le ? (x >> (8 * i)) : (x >> (8 * (3 - i))));
    }

    std::vector<unsigned char> bytesOf (CFDataRef d)
    {
        const auto* p = CFDataGetBytePtr (d);
        return std::vector<unsigned char> (p, p + CFDataGetLength (d));
    }

    // Fim do bloco da Waves que comeca em "start" (numeros grandes ja lidos): XML + "<Bypass .../>" + quebra de linha
    size_t wavesBlockEnd (const std::vector<unsigned char>& v, size_t start, bool le)
    {
        const size_t xmlLen = rd32 (v, start + 20, le);
        size_t end = start + 28 + xmlLen;
        if (end > v.size()) return v.size();
        static const char* by = "<Bypass";
        if (end + 7 <= v.size() && std::memcmp (v.data() + end, by, 7) == 0)
        {
            while (end + 1 < v.size() && ! (v[end] == '/' && v[end + 1] == '>')) ++end;
            end = std::min (v.size(), end + 2);
            while (end < v.size() && (v[end] == '\n' || v[end] == '\r')) ++end;
        }
        return end;
    }
}

bool mavAuMergeState (const void* defBytes, size_t defSize, const void* sceneBytes, size_t sceneSize,
                      std::vector<unsigned char>& out, std::string& info)
{
    CFDictionaryRef scene = readDict (sceneBytes, sceneSize);
    if (scene == nullptr) { info = "cena nao e plist"; return false; }
    CFDataRef sceneData = (CFDataRef) CFDictionaryGetValue (scene, CFSTR ("data"));
    if (sceneData == nullptr || CFGetTypeID (sceneData) != CFDataGetTypeID()) { CFRelease (scene); info = "cena sem data"; return false; }
    const auto ours = bytesOf (sceneData);   // nosso bloco: numeros big-endian, "XPst" no byte 24
    CFDictionaryRef def = readDict (defBytes, defSize);
    if (def == nullptr || findTag (ours, "XPst") != 24) { CFRelease (scene); if (def) CFRelease (def); info = "sem padrao"; return false; }

    CFMutableDictionaryRef merged = CFDictionaryCreateMutableCopy (nullptr, 0, def);
    CFRelease (def);

    // procura no padrao o valor com o bloco da Waves
    const CFIndex n = CFDictionaryGetCount (merged);
    std::vector<const void*> keys ((size_t) n), vals ((size_t) n);
    CFDictionaryGetKeysAndValues (merged, keys.data(), vals.data());
    bool replaced = false;
    for (CFIndex i = 0; i < n && ! replaced; ++i)
    {
        if (CFGetTypeID (vals[(size_t) i]) != CFDataGetTypeID()) continue;
        auto d = bytesOf ((CFDataRef) vals[(size_t) i]);
        const long px = findTag (d, "XPst");
        if (px < 24) continue;
        const size_t k = (size_t) px - 24;
        const bool le = rd32 (d, k + 4, false) != 3 && rd32 (d, k + 4, true) == 3;

        std::vector<unsigned char> blk = ours;   // mesma ordem de bytes do padrao
        if (le)
            for (size_t o : { (size_t) 0, (size_t) 4, (size_t) 8, (size_t) 20 })
                wr32 (blk, o, rd32 (ours, o, false), true);

        const size_t oldEnd = wavesBlockEnd (d, k, le);
        std::vector<unsigned char> nd (d.begin(), d.begin() + (long) k);
        nd.insert (nd.end(), blk.begin(), blk.end());
        nd.insert (nd.end(), d.begin() + (long) oldEnd, d.end());

        // tamanho total antes do bloco (se houver): corrige
        if (k >= 4)
        {
            const size_t oldRest = d.size() - k, newRest = nd.size() - k;
            for (bool e : { false, true })
                if (rd32 (d, k - 4, e) == (uint32_t) oldRest) { wr32 (nd, k - 4, (uint32_t) newRest, e); break; }
        }

        CFDataRef nv = CFDataCreate (nullptr, nd.data(), (CFIndex) nd.size());
        CFDictionarySetValue (merged, keys[(size_t) i], nv);
        CFRelease (nv);
        char kn[128] = {};
        if (CFGetTypeID (keys[(size_t) i]) == CFStringGetTypeID())
            CFStringGetCString ((CFStringRef) keys[(size_t) i], kn, sizeof (kn), kCFStringEncodingUTF8);
        info = std::string ("bloco Waves trocado em '") + kn + "' (inicio " + std::to_string (k)
             + (le ? ", little-endian)" : ", big-endian)");
        replaced = true;
    }
    if (! replaced)
    {
        CFDictionarySetValue (merged, CFSTR ("data"), sceneData);
        info = "padrao sem bloco Waves: data da cena no plist padrao";
    }
    CFRelease (scene);

    CFDataRef xml = CFPropertyListCreateData (nullptr, merged, kCFPropertyListXMLFormat_v1_0, 0, nullptr);
    CFRelease (merged);
    if (xml == nullptr) { info += " (falha ao gravar)"; return false; }
    out = bytesOf (xml);
    CFRelease (xml);
    return true;
}

#else
bool mavAuNameAndVendor (const std::string&, std::string&, std::string&) { return false; }
std::string mavAuStateSummary (const void*, size_t) { return {}; }
bool mavAuMergeState (const void*, size_t, const void*, size_t, std::vector<unsigned char>&, std::string&) { return false; }
#endif
