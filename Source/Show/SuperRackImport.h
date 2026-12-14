// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include "SqliteReader.h"
#include "Common/Text.h"
#include "Show/Show.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <map>
#include <set>

namespace mav
{

/** Importa uma sessão do SuperRack Performer (.sprk = banco SQLite) para o formato
    de show do Mix Ao Vivo (MIXAOVIVO_SHOW). Traz: nome dos racks, plugins de cada slot com
    os ajustes, bypass, ganho de entrada/saída, mute, rack on/off, snapshots e o estado atual.
    As entradas/saídas (patch) não vêm do arquivo: ficam as do show atual. */
class SuperRackImport
{
public:
    struct PlugInfo
    {
        juce::String name, vendor, fourcc;
        bool isWaves() const { return vendor.containsIgnoreCase ("Waves"); }
        juce::String key() const { return vendor + "|" + name + "|" + fourcc; }
        // "Mono" / "Stereo" pelo último caractere do 4CC da Waves (ex.: EQ3M, EQ3S)
        juce::String wavesFlavour() const
        {
            const auto c = fourcc.getLastCharacter();
            return c == 'M' ? "Mono" : c == 'S' ? "Stereo" : juce::String();
        }
    };

    // ---------- leitura da sessão ----------
    bool load (const juce::File& f, juce::String& error)
    {
        sessionName = f.getFileNameWithoutExtension();
        if (! db.open (f, error)) return false;
        if (! db.hasTable ("plug") || ! db.hasTable ("snapshot_chainer") || ! db.hasTable ("object"))
        {
            error = "Este arquivo não parece ser uma sessão do SuperRack."_t;
            return false;
        }
        if (f.getSiblingFile (f.getFileName() + "-wal").getSize() > 0)
            warnings.add ("A sessão ainda estava aberta no SuperRack (arquivo -wal): o que não foi salvo pode faltar."_t);

        auto info = db.read ("info");
        if (! info.rows.empty())
            appType = info.get (0, "application_type").toString();

        // racks = objetos do tipo 0 (Input)
        auto obj = db.read ("object");
        for (size_t i = 0; i < obj.rows.size(); ++i)
            if ((int) obj.get (i, "obj_type") == 0)
                rackOfChainer[(int) obj.get (i, "id")] = (int) obj.get (i, "obj_index");

        auto cfg = db.read ("config_info");
        for (size_t i = 0; i < cfg.rows.size(); ++i)
            if ((int) cfg.get (i, "track_type") == 0) numRacks = (int) cfg.get (i, "num_tracks");
        numRacks = juce::jlimit (0, maxRacks, numRacks);

        auto pn = db.read ("chainer_params");
        std::map<int, juce::String> pname;
        for (size_t i = 0; i < pn.rows.size(); ++i) pname[(int) pn.get (i, "id")] = pn.get (i, "name").toString();

        auto defs = db.read ("chainer_params_default_values");
        for (size_t i = 0; i < defs.rows.size(); ++i)
            if ((int) defs.get (i, "obj_type") == 0)
                defaults[pname[(int) defs.get (i, "param_id")]] = (double) defs.get (i, "param_value");

        auto sp = db.read ("snapshot_chainer_params");
        for (size_t i = 0; i < sp.rows.size(); ++i)
        {
            const int ch = (int) sp.get (i, "chainer_id");
            if (! rackOfChainer.count (ch)) continue;
            params[{ (int) sp.get (i, "snapshot_id"), rackOfChainer[ch] }][pname[(int) sp.get (i, "param_id")]] = (double) sp.get (i, "param_value");
        }

        auto sc = db.read ("snapshot_chainer");
        for (size_t i = 0; i < sc.rows.size(); ++i)
        {
            const int ch = (int) sc.get (i, "chainer_id");
            if (! rackOfChainer.count (ch)) continue;
            rackNames[{ (int) sc.get (i, "snapshot_id"), rackOfChainer[ch] }] = sc.get (i, "name").toString();
        }

        // patch: interface -> rack (entrada A = seção 0, B = seção 1) e rack -> saída.
        // O SuperRack numera o banco 1 a partir de 64: o canal da interface é o resto por 64.
        if (db.hasTable ("routes"))
        {
            auto rt = db.read ("routes");
            for (size_t i = 0; i < rt.rows.size(); ++i)
            {
                const int sc = (int) rt.get (i, "src_cluster_type"), dc = (int) rt.get (i, "dst_cluster_type");
                if (sc == 10 && dc == 0)   // Inputs -> rack
                {
                    const int rack = (int) rt.get (i, "dst_cluster_type_index");
                    const int sec = (int) rt.get (i, "dst_section_index"), lr = (int) rt.get (i, "dst_channel_index");
                    const int ch = (int) rt.get (i, "src_channel_index");
                    if (ch >= 0 && (sec == 0 || sec == 1) && (lr == 0 || lr == 1))
                        (sec == 0 ? patch[rack].inA : patch[rack].inB)[lr] = ch % 64;
                }
                else if (sc == 0 && dc == 11)   // rack -> Outputs
                {
                    const int rack = (int) rt.get (i, "src_cluster_type_index");
                    const int sec = (int) rt.get (i, "src_section_index"), lr = (int) rt.get (i, "src_channel_index");
                    const int ch = (int) rt.get (i, "dst_channel_index");
                    if (ch >= 0 && (sec == 0 || sec == 1) && (lr == 0 || lr == 1))
                        (sec == 0 ? patch[rack].outA : patch[rack].outB)[lr] = ch % 64;
                }
            }
        }

        auto pr = db.read ("plugin_preset");
        for (size_t i = 0; i < pr.rows.size(); ++i) presets[(int) pr.get (i, "id")] = pr.get (i, "preset").toString();

        auto pl = db.read ("plug");
        for (size_t i = 0; i < pl.rows.size(); ++i)
        {
            const int ch = (int) pl.get (i, "chainer_id");
            if (! rackOfChainer.count (ch)) continue;    // só plugins de racks (não inserts externos)
            Plug p;
            p.id = (int) pl.get (i, "id");
            p.rack = rackOfChainer[ch];
            p.slot = (int) pl.get (i, "slot");
            p.info.name = pl.get (i, "plugin_name").toString();
            p.info.vendor = pl.get (i, "vendor_name").toString();
            p.info.fourcc = pl.get (i, "plugin_4cc").toString();
            p.disabled = (int) pl.get (i, "disabled") != 0;
            if (! juce::isPositiveAndBelow (p.rack, maxRacks) || ! juce::isPositiveAndBelow (p.slot, slotsPerRack)) continue;
            plugs.push_back (p);
            numRacks = juce::jmax (numRacks, p.rack + 1);
        }

        auto spl = db.read ("snapshot_plugin");
        for (size_t i = 0; i < spl.rows.size(); ++i)
        {
            PlugState s;
            s.presetId = (int) spl.get (i, "preset_id");
            s.bypass = (int) spl.get (i, "bypass") != 0;
            s.mute = (int) spl.get (i, "mute") != 0;
            plugStates[{ (int) spl.get (i, "snapshot_id"), (int) spl.get (i, "plug_id") }] = s;
        }

        auto sn = db.read ("snapshot");
        for (size_t i = 0; i < sn.rows.size(); ++i)
        {
            const int id = (int) sn.get (i, "id");
            if (id < 0) continue;   // -1 = "Active" (estado atual)
            Snap s { id, (int) sn.get (i, "number"), sn.get (i, "name").toString(), sn.get (i, "note").toString(), (double) sn.get (i, "tempo") };
            snaps.push_back (s);
        }
        std::sort (snaps.begin(), snaps.end(), [] (const Snap& a, const Snap& b) { return a.number < b.number; });

        auto rs = db.read ("recalled_snapshot");
        if (! rs.rows.empty()) recalledNumber = (int) rs.get (0, "number");
        return true;
    }

    /** Plugins diferentes usados na sessão (para localizar cada um no computador). */
    std::vector<PlugInfo> distinctPlugins() const
    {
        std::vector<PlugInfo> out;
        std::set<juce::String> seen;
        for (auto& p : plugs)
            if (seen.insert (p.info.key()).second) out.push_back (p.info);
        return out;
    }

    /** Monta o show. found: descrição do plugin já localizado (chave PlugInfo::key()).
        currentRacks: racks do show atual (para manter as entradas/saídas). */
    juce::ValueTree buildShow (const std::map<juce::String, juce::PluginDescription>& found,
                               const juce::ValueTree& currentRacks)
    {
        juce::ValueTree t ("MIXAOVIVO_SHOW");
        t.setProperty ("version", 1, nullptr);
        t.setProperty ("name", sessionName, nullptr);
        t.setProperty ("notes", "Importado do SuperRack: " + sessionName, nullptr);
        t.setProperty ("bpm", 120.0, nullptr);

        juce::ValueTree cur ("CURRENT");
        for (int r = 0; r < numRacks; ++r) cur.appendChild (rackTree (-1, r, found, currentRacks), nullptr);
        t.appendChild (cur, nullptr);

        juce::ValueTree st ("SNAPSHOTS");
        int currentIndex = -1;
        for (size_t i = 0; i < snaps.size(); ++i)
        {
            auto& s = snaps[i];
            juce::ValueTree sn ("SNAPSHOT");
            sn.setProperty ("name", s.name.isNotEmpty() ? s.name : "Snapshot " + juce::String (s.number), nullptr);
            sn.setProperty ("notes", s.note, nullptr);
            sn.setProperty ("midi", -1, nullptr);
            sn.setProperty ("bpm", s.tempo > 0 ? s.tempo : 120.0, nullptr);
            sn.setProperty ("scopeBpm", true, nullptr);
            sn.setProperty ("scopeWindows", false, nullptr);
            sn.setProperty ("scopeHot", false, nullptr);
            juce::StringArray sc;
            for (int r = 0; r < maxRacks; ++r) sc.add (juce::String::toHexString ((int) ScopeItem::all));
            sn.setProperty ("scope", sc.joinIntoString (","), nullptr);
            juce::ValueTree racks ("RACKS");
            for (int r = 0; r < numRacks; ++r) racks.appendChild (rackTree (s.id, r, found, currentRacks), nullptr);
            sn.appendChild (racks, nullptr);
            st.appendChild (sn, nullptr);
            if (s.number == recalledNumber) currentIndex = (int) i;
        }
        t.appendChild (st, nullptr);
        t.setProperty ("current", currentIndex, nullptr);
        return t;
    }

    // ---------- conversão do ajuste do plugin ----------
    /** Preset do SuperRack -> estado no formato do Mix Ao Vivo (getStateInformation do JUCE).
        VST3 de outras marcas: o SuperRack guarda um .vstpreset completo (em base64). */
    static bool convertPreset (const juce::String& preset, const juce::PluginDescription& desc, juce::MemoryBlock& out)
    {
        const auto txt = preset.trim();
        if (txt.startsWith ("<"))
        {
            if (desc.pluginFormatName == "VST3") return wavesPresetToJuceState (preset, out);
            if (desc.pluginFormatName == "AudioUnit") return wavesPresetToAuState (preset, desc, out);
            return false;
        }

        juce::MemoryOutputStream rawStream;   // base64 padrão (não o formato próprio do JUCE)
        if (! juce::Base64::convertFromBase64 (rawStream, txt.removeCharacters (" \t\r\n"))) return false;
        const auto raw = rawStream.getMemoryBlock();
        if (desc.pluginFormatName != "VST3") return false;
        return vstPresetToJuceState (raw, out);
    }

    /** Preset XML da Waves (PresetChunkXMLTree) -> estado VST3 do WaveShell.
        O componente da Waves guarda: [tamanho][3][1][subcomp 4cc][setup][tamanho do XML]["XPst"][XML][<Bypass/>]. */
    static bool wavesPresetToJuceState (const juce::String& presetXml, juce::MemoryBlock& out)
    {
        juce::MemoryBlock comp;
        if (! wavesComponentChunk (presetXml, comp)) return false;
        juce::XmlElement state ("VST3PluginState");
        state.createNewChildElement ("IComponent")->addTextElement (comp.toBase64Encoding());
        juce::AudioProcessor::copyXmlToBinary (state, out);
        return true;
    }

    /** Preset XML da Waves -> estado de Audio Unit (Mac): plist do ClassInfo com o mesmo bloco da Waves em "data".
        É o formato que o JUCE passa para kAudioUnitProperty_ClassInfo. */
    static bool wavesPresetToAuState (const juce::String& presetXml, const juce::PluginDescription& desc, juce::MemoryBlock& out)
    {
        juce::MemoryBlock comp;
        if (! wavesComponentChunk (presetXml, comp)) return false;
        // identificador do AU no JUCE: "AudioUnit:Effects/aufx,QDZM,KsWV"
        const auto codes = juce::StringArray::fromTokens (desc.fileOrIdentifier.fromLastOccurrenceOf ("/", false, false), ",", "");
        if (codes.size() < 3) return false;
        auto fcc = [] (const juce::String& c) -> juce::int64
        {
            if (c.getNumBytesAsUTF8() != 4) return -1;
            auto* b = c.toRawUTF8();
            return (juce::int64) (((juce::uint32) (juce::uint8) b[0] << 24) | ((juce::uint32) (juce::uint8) b[1] << 16)
                                | ((juce::uint32) (juce::uint8) b[2] << 8) | (juce::uint32) (juce::uint8) b[3]);
        };
        const auto type = fcc (codes[0]), sub = fcc (codes[1]), manu = fcc (codes[2]);
        if (type < 0 || sub < 0 || manu < 0) return false;
        juce::String pl;
        pl << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
           << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
           << "<plist version=\"1.0\"><dict>"
           << "<key>data</key><data>" << juce::Base64::toBase64 (comp.getData(), comp.getSize()) << "</data>"
           << "<key>manufacturer</key><integer>" << manu << "</integer>"
           << "<key>name</key><string>SuperRack</string>"
           << "<key>subtype</key><integer>" << sub << "</integer>"
           << "<key>type</key><integer>" << type << "</integer>"
           << "<key>version</key><integer>0</integer>"
           << "</dict></plist>";
        out.reset();
        out.append (pl.toRawUTF8(), pl.getNumBytesAsUTF8());
        return true;
    }

    /** O bloco que o componente da Waves guarda: [tamanho][3][1][subcomp 4cc][setup][tamanho do XML]["XPst"][XML][<Bypass/>]. */
    static bool wavesComponentChunk (const juce::String& presetXml, juce::MemoryBlock& outComp)
    {
        auto xml = juce::parseXML (presetXml);
        if (xml == nullptr || ! xml->hasTagName ("PresetChunkXMLTree")) return false;
        juce::String sub, setup = "SETUP_A";
        if (auto* pre = xml->getChildByName ("Preset"))
            if (auto* hd = pre->getChildByName ("PresetHeader"))
            {
                sub = hd->getChildElementAllSubText ("PluginSubComp", {}).trim();
                setup = hd->getChildElementAllSubText ("ActiveSetup", "SETUP_A").trim();
            }
        if (sub.length() != 4) return false;
        const juce::String setTag = setup.endsWithIgnoreCase ("B") ? "setB" : "setA";

        const juce::String nl = juce::String::charToString (10);
        juce::String body = presetXml.trimEnd() + nl;
        const auto xmlBytes = (juce::uint32) body.getNumBytesAsUTF8();
        juce::MemoryOutputStream comp;
        auto be32 = [&comp] (juce::uint32 v) { comp.writeIntBigEndian ((int) v); };
        be32 (28 + xmlBytes);
        be32 (3);
        be32 (1);
        comp.write (sub.toRawUTF8(), 4);
        comp.write (setTag.toRawUTF8(), 4);
        be32 (xmlBytes);
        comp.write ("XPst", 4);
        comp.write (body.toRawUTF8(), xmlBytes);
        const juce::String bypass = "<Bypass Version=\"1\" Bypass=\"0\" />" + nl;
        comp.write (bypass.toRawUTF8(), bypass.getNumBytesAsUTF8());
        outComp = comp.getMemoryBlock();
        return true;
    }

    static bool vstPresetToJuceState (const juce::MemoryBlock& raw, juce::MemoryBlock& out)
    {
        auto* d = static_cast<const juce::uint8*> (raw.getData());
        const auto size = raw.getSize();
        if (size < 48 || std::memcmp (d, "VST3", 4) != 0) return false;
        auto rd64 = [d] (size_t o) { juce::int64 v = 0; for (int i = 7; i >= 0; --i) v = (v << 8) | d[o + (size_t) i]; return v; };
        auto rd32 = [d] (size_t o) { return (juce::int32) ((juce::uint32) d[o] | (juce::uint32) d[o + 1] << 8 | (juce::uint32) d[o + 2] << 16 | (juce::uint32) d[o + 3] << 24); };
        const auto listOff = (size_t) rd64 (40);
        if (listOff + 8 > size || std::memcmp (d + listOff, "List", 4) != 0) return false;
        const int n = rd32 (listOff + 4);
        juce::MemoryBlock comp, cont;
        for (int i = 0; i < n && listOff + 8 + (size_t) (i + 1) * 20 <= size; ++i)
        {
            const size_t e = listOff + 8 + (size_t) i * 20;
            const auto off = (size_t) rd64 (e + 4), len = (size_t) rd64 (e + 12);
            if (off + len > size) continue;
            if (std::memcmp (d + e, "Comp", 4) == 0) comp = juce::MemoryBlock (d + off, len);
            if (std::memcmp (d + e, "Cont", 4) == 0) cont = juce::MemoryBlock (d + off, len);
        }
        if (comp.isEmpty()) return false;
        juce::XmlElement state ("VST3PluginState");
        state.createNewChildElement ("IComponent")->addTextElement (comp.toBase64Encoding());
        if (! cont.isEmpty())
            state.createNewChildElement ("IEditController")->addTextElement (cont.toBase64Encoding());
        juce::AudioProcessor::copyXmlToBinary (state, out);
        return true;
    }

    juce::String sessionName, appType;
    juce::StringArray warnings;
    int numRacks = 0;
    int patchedRacks = 0;   // racks que receberam o patch de entrada/saída da cena
    int countSnapshots() const { return (int) snaps.size(); }
    int countPlugins() const { return (int) plugs.size(); }

private:
    struct Plug { int id = 0, rack = 0, slot = 0; PlugInfo info; bool disabled = false; };
    struct PlugState { int presetId = -1; bool bypass = false, mute = false; };
    struct Snap { int id; int number; juce::String name, note; double tempo; };

    SqliteReader db;
    std::map<int, int> rackOfChainer;                          // object.id -> índice do rack
    std::map<juce::String, double> defaults;                   // valor padrão de cada parâmetro do rack
    std::map<std::pair<int, int>, std::map<juce::String, double>> params;   // (snapshot, rack) -> parâmetros
    std::map<std::pair<int, int>, juce::String> rackNames;
    std::map<int, juce::String> presets;
    std::map<std::pair<int, int>, PlugState> plugStates;       // (snapshot, plug)
    std::vector<Plug> plugs;
    std::vector<Snap> snaps;
    int recalledNumber = -999;

    struct RackPatch { int inA[2] { -1, -1 }, inB[2] { -1, -1 }, outA[2] { -1, -1 }, outB[2] { -1, -1 }; };
    std::map<int, RackPatch> patch;   // rack -> canais (L, R) de cada entrada/saída

    /** canais L/R -> IOSel do Mix Ao Vivo (mono, ou estéreo com canais seguidos) */
    static juce::var sel (const int (&lr)[2])
    {
        IOSel s;
        s.channel = lr[1] >= 0 ? juce::jmin (lr[0], lr[1]) : lr[0];
        s.stereo = lr[1] >= 0 && std::abs (lr[1] - lr[0]) == 1;
        return s.encode();
    }

    bool hasParam (int snap, int rack, const juce::String& name) const
    {
        for (int s : { snap, -1 })
        {
            auto it = params.find ({ s, rack });
            if (it != params.end() && it->second.count (name)) return true;
        }
        return false;
    }

    /** Paleta dos racks do SuperRack (PARAM_COLOR_VALUE, 0..31; o seletor tem 2 páginas de 16).
        Página 2 (16..31) copiada do seletor de cor do SuperRack (print do Mac, 09/12/2026); da página 1 só o 0 (amarelo)
        foi visto. 0 = ainda desconhecida: o rack mantém a cor que tinha. */
    static juce::Colour superRackColour (int index)
    {
        static const juce::uint32 palette[32] = {
            0xffd8cc58, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0,
            0xff101018, 0xff1e2466, 0xff1f4ac8, 0xff2e3594, 0xff1d3f6e, 0xff136068, 0xff1a6c3c, 0xff0e3d35,
            0xffa30d0d, 0xff7a2c12, 0xffc93a3c, 0xff9e5c30, 0xff5c1232, 0xff70187a, 0xff5c2c9c, 0xff8c3cac };
        const auto v = palette[juce::jlimit (0, 31, index)];
        return v == 0 ? juce::Colour() : juce::Colour (v);
    }

    double param (int snap, int rack, const juce::String& name) const
    {
        for (int s : { snap, -1 })
        {
            auto it = params.find ({ s, rack });
            if (it != params.end())
            {
                auto p = it->second.find (name);
                if (p != it->second.end()) return p->second;
            }
            if (s == -1) break;
        }
        auto d = defaults.find (name);
        return d != defaults.end() ? d->second : 0.0;
    }

    juce::ValueTree rackTree (int snap, int r, const std::map<juce::String, juce::PluginDescription>& found,
                              const juce::ValueTree& currentRacks)
    {
        juce::ValueTree t ("RACK");
        t.setProperty ("index", r, nullptr);
        t.setProperty ("used", true, nullptr);
        juce::String name;
        if (rackNames.count ({ snap, r })) name = rackNames[{ snap, r }];
        else if (rackNames.count ({ -1, r })) name = rackNames[{ -1, r }];
        t.setProperty ("name", name.isNotEmpty() ? name : "Rack " + juce::String (r + 1), nullptr);

        // patch de entrada/saída: o da cena; rack sem patch na cena mantém o do show atual
        auto old = currentRacks.getChildWithProperty ("index", r);
        for (auto* k : { "inA", "inB", "outA", "outB" })
            t.setProperty (k, old.isValid() ? old.getProperty (k, -1) : juce::var (-1), nullptr);
        t.setProperty ("useInB", old.isValid() ? old.getProperty ("useInB", false) : juce::var (false), nullptr);
        t.setProperty ("outBOn", old.isValid() ? old.getProperty ("outBOn", false) : juce::var (false), nullptr);
        if (auto it = patch.find (r); it != patch.end())
        {
            const auto& io = it->second;
            if (io.inA[0] >= 0)  t.setProperty ("inA",  sel (io.inA),  nullptr);
            if (io.inB[0] >= 0)  t.setProperty ("inB",  sel (io.inB),  nullptr);
            if (io.outA[0] >= 0) t.setProperty ("outA", sel (io.outA), nullptr);
            if (io.outB[0] >= 0) t.setProperty ("outB", sel (io.outB), nullptr);
            t.setProperty ("useInB", param (snap, r, "PARAM_INPUT_CHOOSE_BANK") > 0.5 && io.inB[0] >= 0, nullptr);
            t.setProperty ("outBOn", false, nullptr);
            ++patchedRacks;
        }

        // cor: índice 0..31 da paleta do SuperRack
        const auto srColour = hasParam (snap, r, "PARAM_COLOR_VALUE") ? superRackColour ((int) param (snap, r, "PARAM_COLOR_VALUE"))
                                                                       : juce::Colour (0xff3a3f47); // sem cor no SuperRack = cinza
        if (! srColour.isTransparent())
            t.setProperty ("colour", srColour.toString(), nullptr);
        else if (old.isValid() && old.hasProperty ("colour"))
            t.setProperty ("colour", old["colour"], nullptr);

        const double trim = param (snap, r, "PARAM_INPUT_DIGITAL_TRIM") + param (snap, r, "PARAM_INPUT_GAIN_FADER");
        t.setProperty ("inGain", juce::jlimit (-60.0, 24.0, trim), nullptr);
        t.setProperty ("outGain", juce::jlimit (-60.0, 24.0, param (snap, r, "PARAM_OUTPUT_GAIN")), nullptr);
        t.setProperty ("on", param (snap, r, "PARAM_IN_ON_OFF") > 0.5, nullptr);
        t.setProperty ("mute", param (snap, r, "PARAM_OUTPUT_MAIN_MUTE") > 0.5, nullptr);
        t.setProperty ("amOn", param (snap, r, "PARAM_AUTOMIX_ASSIGN") > 0.5, nullptr);
        t.setProperty ("amMode", 0, nullptr);
        t.setProperty ("amWeight", 0.0, nullptr);
        t.setProperty ("latGroup", 0, nullptr);
        t.setProperty ("linkGroup", 0, nullptr);

        for (auto& p : plugs)
        {
            if (p.rack != r) continue;
            auto f = found.find (p.info.key());
            if (f == found.end()) continue;   // plugin não encontrado neste computador
            PlugState ps;
            if (plugStates.count ({ snap, p.id })) ps = plugStates[{ snap, p.id }];
            else if (plugStates.count ({ -1, p.id })) ps = plugStates[{ -1, p.id }];

            juce::ValueTree st ("SLOT");
            st.setProperty ("index", p.slot, nullptr);
            st.setProperty ("bypass", ps.bypass || ps.mute || p.disabled, nullptr);
            if (auto xml = f->second.createXml())
                st.setProperty ("desc", xml->toString (juce::XmlElement::TextFormat().singleLine()), nullptr);
            if (presets.count (ps.presetId))
            {
                juce::MemoryBlock state;
                if (convertPreset (presets[ps.presetId], f->second, state))
                    st.setProperty ("state", state.toBase64Encoding(), nullptr);
                else
                    warnings.addIfNotAlreadyThere ("Ajuste de " + p.info.name + " não pôde ser convertido (ficou o padrão do plugin)."_t);
            }
            t.appendChild (st, nullptr);
        }
        return t;
    }
};

} // namespace mav
