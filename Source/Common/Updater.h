// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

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

    static juce::String fetch (const juce::String& url, int& status, bool api)
    {
        status = 0;
        auto stream = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                             .withConnectionTimeoutMs (10000)
                                                             .withNumRedirectsToFollow (10)
                                                             .withExtraHeaders (api ? "Accept: application/vnd.github+json\r\nUser-Agent: MixAoVivo"
                                                                                    : "User-Agent: MixAoVivo")
                                                             .withStatusCode (&status));
        return stream != nullptr ? stream->readEntireStreamAsString() : juce::String();
    }

    /** Escolhe o instalador deste sistema numa lista de arquivos [{name, url|browser_download_url, size}]. */
    static void pickAsset (Info& info, const juce::var& files)
    {
        if (auto* list = files.getArray())
            for (auto& a : *list)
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
                    info.url = a.hasProperty ("url") ? a["url"].toString() : a["browser_download_url"].toString();
                    info.assetName = name;
                    info.size = (juce::int64) a["size"];
                    return;
                }
            }
    }

    static Info check()
    {
        Info info;
        int status = 0;
        const auto base = juce::String ("https://github.com/") + repo;

        // 1) versao.json publicado junto com cada versão: é um arquivo comum, sem limite de consultas
        auto text = fetch (base + "/releases/latest/download/versao.json", status, false);
        auto j = status == 200 ? juce::JSON::parse (text) : juce::var();
        if (j.hasProperty ("version"))
        {
            info.version = j["version"].toString().trimCharactersAtStart ("vV");
            info.notes = j["notes"].toString();
            pickAsset (info, j["files"]);
        }
        else
        {
            // 2) versões antigas, sem versao.json: API do GitHub (limite de 60 consultas por hora por internet)
            text = fetch (juce::String ("https://api.github.com/repos/") + repo + "/releases/latest", status, true);
            if (status == 0 && text.isEmpty()) { info.error = "Sem conexão com a internet (ou o GitHub não respondeu)."_t; return info; }
            if (status == 404) { info.error = "Ainda não há nenhuma versão publicada."_t; return info; }
            if (status == 403 || status == 429)
            {
                info.error = "O GitHub limitou as consultas desta internet por um tempo. Tente de novo em 1 hora."_t;
                return info;
            }
            if (status != 200) { info.error = "O GitHub respondeu com erro "_t + juce::String (status) + "."; return info; }
            j = juce::JSON::parse (text);
            info.version = j["tag_name"].toString().trimCharactersAtStart ("vV");
            info.notes = j["body"].toString();
            pickAsset (info, j["assets"]);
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
        // Troca o app depois que ele fecha. Registro em ~/Library/Logs/MixAoVivo/atualizacao.log.
        // ATENÇÃO: gravar com fim de linha "\n" (o padrão do replaceWithText é "\r\n", que quebra o bash).
        const juce::String body = 
            "#!/bin/bash\n"
            "PID=\"$1\"; DMG=\"$2\"; APP=\"$3\"; MSG=\"$4\"\n"
            "LOG=\"$HOME/Library/Logs/MixAoVivo/atualizacao.log\"\n"
            "mkdir -p \"$(dirname \"$LOG\")\"\n"
            "exec >>\"$LOG\" 2>&1\n"
            "echo \"=== $(date) atualizando $APP com $DMG\"\n"
            "for i in $(seq 1 240); do kill -0 \"$PID\" 2>/dev/null || break; sleep 0.5; done\n"
            "falhou() {\n"
            "  echo \"FALHOU: $1\"\n"
            "  [ -n \"$MNT\" ] && hdiutil detach \"$MNT\" -quiet\n"
            "  open \"$DMG\"\n"
            "  osascript -e 'on run argv' -e 'display dialog (item 1 of argv) buttons {\"OK\"} default button 1 with title \"Mix Ao Vivo\"' -e 'end run' \"$MSG ($1)\" >/dev/null 2>&1\n"
            "  exit 1\n"
            "}\n"
            "# destino: o app em uso; se ele estiver dentro do .dmg ou numa pasta somente leitura, vai para Aplicativos\n"
            "DEST=\"$APP\"\n"
            "case \"$APP\" in /Volumes/*|*/AppTranslocation/*) DEST=\"/Applications/Mix Ao Vivo.app\" ;; esac\n"
            "DIR=\"$(dirname \"$DEST\")\"\n"
            "if [ ! -w \"$DIR\" ]; then DEST=\"$HOME/Applications/Mix Ao Vivo.app\"; DIR=\"$HOME/Applications\"; mkdir -p \"$DIR\"; fi\n"
            "echo \"destino: $DEST\"\n"
            "MNT=\"$(mktemp -d /tmp/mixaovivo.XXXXXX)\"\n"
            "hdiutil attach \"$DMG\" -nobrowse -noautoopen -quiet -mountpoint \"$MNT\" || { MNT=\"\"; falhou \"dmg\"; }\n"
            "SRC=\"$(ls -d \"$MNT\"/*.app 2>/dev/null | head -1)\"\n"
            "[ -d \"$SRC\" ] || falhou \"dmg sem app\"\n"
            "NOVO=\"$DIR/.Mix Ao Vivo (novo).app\"\n"
            "rm -rf \"$NOVO\"\n"
            "ditto \"$SRC\" \"$NOVO\" || falhou \"copia para $DIR\"\n"
            "xattr -dr com.apple.quarantine \"$NOVO\" 2>/dev/null\n"
            "if [ -e \"$DEST\" ]; then\n"
            "  rm -rf \"$DEST\" 2>/dev/null\n"
            "  if [ -e \"$DEST\" ]; then rm -rf \"$NOVO\"; falhou \"macOS bloqueou a troca do app antigo\"; fi\n"
            "fi\n"
            "mv \"$NOVO\" \"$DEST\" || falhou \"renomear\"\n"
            "hdiutil detach \"$MNT\" -quiet\n"
            "echo \"OK: $(defaults read \"$DEST/Contents/Info\" CFBundleShortVersionString 2>/dev/null)\"\n"
            "open \"$DEST\"\n";
        if (! script.replaceWithText (body, false, false, "\n")) { error = "Não foi possível preparar a atualização."_t; return false; }
        auto q = [] (const juce::String& s) { return "'" + s.replace ("'", "'\\''") + "'"; };
        juce::ChildProcess cp;
        const auto cmd = "nohup /bin/bash " + q (script.getFullPathName()) + " " + juce::String ((int) ::getpid()) + " "
                         + q (file.getFullPathName()) + " " + q (app.getFullPathName()) + " "
                         + q ("Não deu para trocar o Mix Ao Vivo sozinho. Na janela que abriu, arraste o Mix Ao Vivo "_t
                              "para a pasta Aplicativos e escolha Substituir."_t) + " >/dev/null 2>&1 &";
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
