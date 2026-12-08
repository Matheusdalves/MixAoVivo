#pragma once
#include <juce_core/juce_core.h>
#include "Common/Text.h"
#if JUCE_MAC
 #include <unistd.h>
#endif

namespace mav
{

/** Atualização do app pelas versões publicadas no GitHub (repositório público só com os instaladores).
    check() e download() bloqueiam: chame numa thread de fundo. */
struct Updater
{
    static constexpr const char* repo = "Matheusdalves/MixAoVivo-atualizacoes";

    struct Info
    {
        bool ok = false;            // a consulta funcionou
        juce::String error;         // motivo, se não funcionou
        juce::String version;       // ex.: "0.3.0"
        juce::String notes;         // texto da versão
        juce::String url;           // instalador deste sistema
        juce::String assetName;
        juce::int64 size = 0;
        bool isNewer() const { return ok && url.isNotEmpty() && compare (version, currentVersion()) > 0; }
    };

    static juce::String currentVersion() { return JUCE_APPLICATION_VERSION_STRING; }

    static int compare (const juce::String& a, const juce::String& b)
    {
        auto pa = juce::StringArray::fromTokens (a.trimCharactersAtStart ("vV"), ".", "");
        auto pb = juce::StringArray::fromTokens (b.trimCharactersAtStart ("vV"), ".", "");
        for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
        {
            const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
            if (x != y) return x < y ? -1 : 1;
        }
        return 0;
    }

    static Info check()
    {
        Info info;
        int status = 0;
        juce::URL u (juce::String ("https://api.github.com/repos/") + repo + "/releases/latest");
        auto stream = u.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                               .withConnectionTimeoutMs (10000)
                                               .withExtraHeaders ("Accept: application/vnd.github+json\r\nUser-Agent: MixAoVivo")
                                               .withStatusCode (&status));
        if (stream == nullptr)
        {
            info.error = "Sem conexão com a internet (ou o GitHub não respondeu)."_t;
            return info;
        }
        const auto text = stream->readEntireStreamAsString();
        if (status == 404) { info.error = "Ainda não há nenhuma versão publicada."_t; return info; }
        if (status != 200) { info.error = "O GitHub respondeu com erro "_t + juce::String (status) + "."; return info; }

        const auto j = juce::JSON::parse (text);
        info.version = j["tag_name"].toString().trimCharactersAtStart ("vV");
        info.notes = j["body"].toString();
        if (auto* assets = j["assets"].getArray())
            for (auto& a : *assets)
            {
                const auto name = a["name"].toString();
               #if JUCE_WINDOWS
                const bool mine = name.endsWithIgnoreCase (".exe");
               #elif JUCE_MAC
                const bool mine = name.endsWithIgnoreCase (".dmg");
               #else
                const bool mine = false;
               #endif
                if (mine)
                {
                    info.url = a["browser_download_url"].toString();
                    info.assetName = name;
                    info.size = (juce::int64) a["size"];
                    break;
                }
            }
        info.ok = info.version.isNotEmpty();
        if (! info.ok) info.error = "Resposta inesperada do GitHub."_t;
        else if (info.url.isEmpty()) info.error = "A versão "_t + info.version + " não tem instalador para este sistema."_t;
        return info;
    }

    /** Baixa o instalador para a pasta temporária. progress (0..1) devolve false para cancelar. */
    static juce::File download (const Info& info, std::function<bool (double)> progress, juce::String& error)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("MixAoVivo-atualizacao");
        dir.createDirectory();
        auto dest = dir.getChildFile (info.assetName);
        dest.deleteFile();

        int status = 0;
        auto in = juce::URL (info.url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                              .withConnectionTimeoutMs (15000)
                                                              .withExtraHeaders ("User-Agent: MixAoVivo")
                                                              .withNumRedirectsToFollow (10)
                                                              .withStatusCode (&status));
        if (in == nullptr || (status != 0 && status != 200)) { error = "Não foi possível baixar a atualização."_t; return {}; }
        juce::int64 total = in->getTotalLength();
        if (total <= 0) total = info.size;

        {
            juce::FileOutputStream out (dest);
            if (! out.openedOk()) { error = "Sem permissão para gravar na pasta temporária."_t; return {}; }
            juce::HeapBlock<char> buf (65536);
            juce::int64 done = 0;
            for (;;)
            {
                const int n = in->read (buf, 65536);
                if (n <= 0) break;
                out.write (buf, (size_t) n);
                done += n;
                if (progress && ! progress (total > 0 ? (double) done / (double) total : 0.0))
                {
                    out.flush();
                    dest.deleteFile();
                    error = "Cancelado.";
                    return {};
                }
            }
            out.flush();
            if (! out.getStatus().wasOk() || done == 0 || (info.size > 0 && done != info.size))
            {
                dest.deleteFile();
                error = "O download veio incompleto. Tente de novo."_t;
                return {};
            }
        }
        return dest;
    }

    /** Inicia a instalação. Depois disso o app deve fechar (o instalador espera ele fechar e abre a versão nova). */
    static bool install (const juce::File& file, juce::String& error)
    {
       #if JUCE_WINDOWS
        if (file.startAsProcess ("/S --launch")) return true;
        error = "Não foi possível abrir o instalador."_t;
        return false;
       #elif JUCE_MAC
        auto app = juce::File::getSpecialLocation (juce::File::currentApplicationFile);   // .../Mix Ao Vivo.app
        const auto script = file.getSiblingFile ("atualizar.sh");
        const juce::String nl = juce::String::charToString (10);
        const juce::String body = juce::StringArray {
            "#!/bin/bash",
            "PID=\"$1\"; DMG=\"$2\"; APP=\"$3\"",
            "while kill -0 \"$PID\" 2>/dev/null; do sleep 0.5; done",
            "MNT=$(mktemp -d)",
            "if ! hdiutil attach \"$DMG\" -nobrowse -quiet -mountpoint \"$MNT\"; then open \"$DMG\"; exit 1; fi",
            "SRC=$(ls -d \"$MNT\"/*.app | head -1)",
            "rm -rf \"$APP.antigo\"",
            "if [ -w \"$(dirname \"$APP\")\" ] && mv \"$APP\" \"$APP.antigo\" && ditto \"$SRC\" \"$APP\"; then",
            "  rm -rf \"$APP.antigo\"; hdiutil detach \"$MNT\" -quiet",
            "  xattr -dr com.apple.quarantine \"$APP\" 2>/dev/null; open \"$APP\"",
            "else",
            "  [ -d \"$APP.antigo\" ] && [ ! -d \"$APP\" ] && mv \"$APP.antigo\" \"$APP\"",
            "  hdiutil detach \"$MNT\" -quiet; open \"$DMG\"",
            "fi" }.joinIntoString (nl) + nl;
        if (! script.replaceWithText (body)) { error = "Não foi possível preparar a atualização."_t; return false; }
        auto q = [] (const juce::String& s) { return "'" + s.replace ("'", "'\\''") + "'"; };
        juce::ChildProcess cp;
        const auto cmd = "nohup /bin/bash " + q (script.getFullPathName()) + " " + juce::String ((int) ::getpid()) + " "
                         + q (file.getFullPathName()) + " " + q (app.getFullPathName()) + " >/dev/null 2>&1 &";
        if (cp.start (juce::StringArray { "/bin/bash", "-c", cmd }, 0)) { cp.waitForProcessToFinish (5000); return true; }
        error = "Não foi possível iniciar a atualização."_t;
        return false;
       #else
        juce::ignoreUnused (file);
        error = "Atualização automática não disponível neste sistema."_t;
        return false;
       #endif
    }
};

} // namespace mav
