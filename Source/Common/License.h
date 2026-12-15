// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include <juce_core/juce_core.h>
#include <juce_cryptography/juce_cryptography.h>
#include <juce_data_structures/juce_data_structures.h>
#include "Common/Text.h"

namespace mav
{

/** Liberação do app por computador.

    - Cada computador tem um código (machineCode), tirado do ID do próprio aparelho.
    - O dono gera a chave daquele código com a chave privada (arquivo dono.chave, que só existe no computador dele
      e nunca vai para o repositório). O app confere a chave com a chave pública abaixo.
    - Para bloquear alguém: o código vai para bloqueados.txt (na raiz do repositório). O app lê essa lista em segundo
      plano e o bloqueio vale na próxima vez que o app abrir (nunca no meio de um show).

    Nada disso roda no áudio: só na abertura do app e numa thread de fundo. */
struct License
{
    /** Chave pública (pode ser vista por qualquer um: ela só confere, não gera chaves). */
    static constexpr const char* publicKey = "5,9d9b9bf071f98d729dd08e3942d053e9293a78c3772b02d5fe57719359564060034d69d26921406851c85b3d6c47c6afd83b4f14977b9cf311061b084eb53e37e7c99e05580639af238577c592c37be57b273f8f63737905b1c644e62908122825ecd2bfb8a2e5f8f59e2cabdaaf8413dfed578313a362bae7464d4d20d9813b";
    static constexpr const char* blockListUrl = "https://raw.githubusercontent.com/Matheusdalves/MixAoVivo/main/bloqueados.txt";
    static constexpr const char* ownerFileName = "dono.chave";
    static constexpr const char* issuedFileName = "chaves_geradas.txt";
    static constexpr const char* keyPrefix = "MAV1-";

    //==========================================================================
    /** Código deste computador, ex.: "K7QD-2MXA-9FJT-B4WE". */
    static juce::String machineCode()
    {
        auto id = juce::SystemStats::getUniqueDeviceID();
        if (id.isEmpty()) id = juce::SystemStats::getComputerName() + "|" + juce::SystemStats::getLogonName();
        return codeFromId (id);
    }

    static juce::String codeFromId (const juce::String& id)
    {
        const juce::SHA256 h ((juce::String ("MixAoVivo|") + id).toUTF8());
        const auto raw = h.getRawData();
        static const char* alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // sem I, O, 0 e 1 (confundem)
        juce::String code;
        int bits = 0, acc = 0, n = 0;
        for (size_t i = 0; i < raw.getSize() && n < 16; ++i)
        {
            acc = (acc << 8) | (int) (juce::uint8) raw[i];
            bits += 8;
            while (bits >= 5 && n < 16)
            {
                bits -= 5;
                code << alphabet[(acc >> bits) & 31];
                if (++n % 4 == 0 && n < 16) code << "-";
            }
            acc &= (1 << bits) - 1;
        }
        return code;
    }

    /** Deixa o código no formato padrão (maiúsculas, sem espaços, com hífens). */
    static juce::String normaliseCode (const juce::String& text)
    {
        auto s = text.toUpperCase().retainCharacters ("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
        if (s.length() != 16) return {};
        return s.substring (0, 4) + "-" + s.substring (4, 8) + "-" + s.substring (8, 12) + "-" + s.substring (12);
    }

    //==========================================================================
    /** Gera a chave para um código (só funciona com a chave privada do dono). */
    static juce::String makeKey (const juce::String& privateKey, const juce::String& code, const juce::String& name)
    {
        const auto cleanName = cleanUserName (name);
        auto value = digest (code, cleanName);
        juce::RSAKey priv (privateKey);
        if (! priv.isValid() || ! priv.applyToValue (value)) return {};

        juce::MemoryOutputStream out;
        out.write (cleanName.toRawUTF8(), cleanName.getNumBytesAsUTF8());
        out.writeByte (0);
        const auto sig = value.toMemoryBlock();
        out.write (sig.getData(), sig.getSize());
        return keyPrefix + juce::Base64::toBase64 (out.getData(), out.getDataSize());
    }

    /** Confere a chave para este código. Devolve o nome de quem foi liberado em nameOut. */
    static bool checkKey (const juce::String& key, const juce::String& code, juce::String* nameOut = nullptr,
                          const juce::String& pubKey = publicKey)
    {
        auto text = key.removeCharacters (" \t\r\n");
        if (! text.startsWith (keyPrefix) || normaliseCode (code).isEmpty()) return false;

        juce::MemoryOutputStream decoded;
        if (! juce::Base64::convertFromBase64 (decoded, text.substring ((int) std::strlen (keyPrefix)))) return false;
        const auto* bytes = static_cast<const char*> (decoded.getData());
        const auto size = decoded.getDataSize();
        if (size < 2) return false;
        size_t zero = 0;
        while (zero < size && bytes[zero] != 0) ++zero;
        if (zero >= size - 1) return false;

        const auto name = juce::String::fromUTF8 (bytes, (int) zero);
        juce::MemoryBlock sig (bytes + zero + 1, size - zero - 1);
        juce::BigInteger value;
        value.loadFromMemoryBlock (sig);

        juce::RSAKey pub (pubKey);
        if (! pub.isValid() || ! pub.applyToValue (value)) return false;
        if (value != digest (normaliseCode (code), name)) return false;
        if (nameOut != nullptr) *nameOut = name;
        return true;
    }

    /** A chave privada confere com a chave pública deste app? */
    static bool isValidOwnerKey (const juce::String& privateKey)
    {
        const juce::String testCode = "TEST-TEST-TEST-TEST";
        const auto k = makeKey (privateKey.trim(), testCode, "teste");
        return k.isNotEmpty() && checkKey (k, testCode);
    }

    //==========================================================================
    /** Pasta de configurações (a mesma do MixAoVivo.settings). */
    static juce::File folder (const juce::PropertiesFile& settings) { return settings.getFile().getParentDirectory(); }

    static juce::String ownerKey (const juce::PropertiesFile& settings)
    {
        const auto f = folder (settings).getChildFile (ownerFileName);
        if (! f.existsAsFile()) return {};
        const auto k = f.loadFileAsString().trim();
        return isValidOwnerKey (k) ? k : juce::String();
    }

    static bool isOwner (const juce::PropertiesFile& settings) { return ownerKey (settings).isNotEmpty(); }

    /** Este computador pode usar o app? (chave válida e não bloqueado, ou é o computador do dono) */
    static bool isLicensed (juce::PropertiesFile& settings, juce::String* nameOut = nullptr)
    {
        if (isOwner (settings)) { if (nameOut != nullptr) *nameOut = "dono"; return true; }
        if (settings.getBoolValue ("licencaBloqueada")) return false;
        return checkKey (settings.getValue ("licenca"), machineCode(), nameOut);
    }

    /** Ativa com a chave colada. Devolve uma mensagem de erro, ou vazio se deu certo. */
    static juce::String activate (juce::PropertiesFile& settings, const juce::String& key)
    {
        if (settings.getBoolValue ("licencaBloqueada"))
            return "Este computador foi bloqueado. Fale com o Matheus."_t;
        juce::String name;
        if (! checkKey (key, machineCode(), &name))
            return "Essa chave não é deste computador. Confira se copiou a chave inteira."_t;
        settings.setValue ("licenca", key.removeCharacters (" \t\r\n"));
        settings.saveIfNeeded();
        juce::Logger::writeToLog ("Licença: computador liberado para "_t + name);
        return {};
    }

    /** Copia o arquivo dono.chave escolhido para a pasta de configurações. */
    static juce::String installOwnerFile (juce::PropertiesFile& settings, const juce::File& source)
    {
        const auto k = source.loadFileAsString().trim();
        if (! isValidOwnerKey (k)) return "Esse arquivo não é a chave de dono deste app."_t;
        const auto dest = folder (settings).getChildFile (ownerFileName);
        dest.getParentDirectory().createDirectory();
        if (! dest.replaceWithText (k)) return "Não consegui gravar a chave em "_t + dest.getFullPathName();
        settings.removeValue ("licencaBloqueada");
        settings.saveIfNeeded();
        return {};
    }

    /** Anota quem foi liberado (só no computador do dono), para saber depois quem usa e quem bloquear. */
    static void recordIssued (const juce::PropertiesFile& settings, const juce::String& code, const juce::String& name)
    {
        folder (settings).getChildFile (issuedFileName)
            .appendText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M") + "  " + code + "  " + cleanUserName (name)
                         + juce::String::charToString (10));
    }

    //==========================================================================
    /** Lê bloqueados.txt (bloqueia). Rode numa thread de fundo. Devolve true se a lista foi lida. */
    static bool fetchBlockList (juce::StringArray& codes)
    {
        int status = 0;
        auto stream = juce::URL (blockListUrl).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                      .withConnectionTimeoutMs (10000)
                                                                      .withNumRedirectsToFollow (5)
                                                                      .withExtraHeaders ("User-Agent: MixAoVivo")
                                                                      .withStatusCode (&status));
        if (stream == nullptr || status != 200) return false;
        codes.clear();
        for (auto& line : juce::StringArray::fromLines (stream->readEntireStreamAsString()))
        {
            const auto c = normaliseCode (line.upToFirstOccurrenceOf ("#", false, false));
            if (c.isNotEmpty()) codes.add (c);
        }
        return true;
    }

    /** Este computador está em bloqueados.txt? -1 = não deu para ler a lista, 0 = não, 1 = sim.
        Rode numa thread de fundo e passe o resultado para applyBlocked() na thread da tela. */
    static int checkBlocked()
    {
        juce::StringArray codes;
        if (! fetchBlockList (codes)) return -1;   // sem internet: mantém como estava
        return codes.contains (machineCode()) ? 1 : 0;
    }

    /** Guarda o resultado de checkBlocked() (o bloqueio vale na próxima abertura). */
    static void applyBlocked (juce::PropertiesFile& settings, int blocked)
    {
        if (blocked < 0 || (blocked == 1) == settings.getBoolValue ("licencaBloqueada")) return;
        juce::Logger::writeToLog (blocked == 1 ? "Licença: este computador está na lista de bloqueados"_t
                                               : "Licença: este computador saiu da lista de bloqueados"_t);
        settings.setValue ("licencaBloqueada", blocked == 1);
        settings.saveIfNeeded();
    }

private:
    static juce::String cleanUserName (const juce::String& name)
    {
        auto s = name.removeCharacters (juce::String::charToString (0) + "\r\n\t").trim();
        return s.isEmpty() ? juce::String ("sem nome") : s.substring (0, 60);
    }

    static juce::BigInteger digest (const juce::String& code, const juce::String& name)
    {
        const juce::SHA256 h ((juce::String ("MAV1|") + code + "|" + name).toUTF8());
        juce::BigInteger b;
        b.loadFromMemoryBlock (h.getRawData());
        return b;
    }
};

} // namespace mav
