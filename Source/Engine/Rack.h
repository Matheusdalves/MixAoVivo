// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>

#include "Common/Text.h"

namespace mav
{

static constexpr int maxRacks      = 64;
static constexpr int slotsPerRack  = 8;
static constexpr int numLatencyGroups = 16;
static constexpr int numLinkGroups    = 16;
static constexpr int maxDelaySamples  = 1 << 15; // ~680 ms a 48 kHz (compensação + atraso manual)

//==============================================================================
/** Seleção de entrada/saída física: -1 = nenhuma; senão canal (0-based) e se é par estéreo. */
struct IOSel
{
    int channel = -1;
    bool stereo = false;

    bool isValid() const noexcept          { return channel >= 0; }
    int numChannels() const noexcept       { return isValid() ? (stereo ? 2 : 1) : 0; }
    int encode() const noexcept            { return channel < 0 ? -1 : (channel | (stereo ? (1 << 16) : 0)); }
    static IOSel decode (int v) noexcept   { IOSel s; if (v >= 0) { s.channel = v & 0xffff; s.stereo = (v >> 16) != 0; } return s; }
    bool operator== (const IOSel& o) const { return channel == o.channel && stereo == o.stereo; }

    juce::String toString() const
    {
        if (! isValid()) return "---";
        return stereo ? juce::String (channel + 1) + "-" + juce::String (channel + 2)
                      : juce::String (channel + 1);
    }
};

//==============================================================================
/** Um plugin carregado num slot do rack. Criado/destruído na thread de mensagens;
    a thread de áudio só enxerga o ponteiro publicado em Rack::slots. */
struct PluginSlot
{
    ~PluginSlot() { if (instance != nullptr) instance->removeListener (&listener); }

    /** Marca o slot quando um parâmetro muda (usado pelos link groups). Qualquer thread. */
    struct DirtyListener : juce::AudioProcessorListener
    {
        DirtyListener (std::atomic<bool>& f, std::atomic<int>& t) : flag (f), touched (t) {}
        void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
        {
            flag.store (true, std::memory_order_relaxed);
            touched.store (index, std::memory_order_relaxed);
        }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        std::atomic<bool>& flag;
        std::atomic<int>& touched;
    };

    std::atomic<bool> paramsDirty { false }; // para os link groups e "snapshot editado"
    std::atomic<int> lastTouched { -1 };     // último parâmetro mexido (Touch and Slide)
    DirtyListener listener { paramsDirty, lastTouched };
    std::unique_ptr<juce::AudioPluginInstance> instance;
    juce::PluginDescription description;
    std::atomic<bool> bypassed { false };
    int numChannels = 2;        // canais usados no processBlock
    int ioChannels = 2;         // 1 = plugin mono, 2 = estéreo
    std::atomic<int> latency { 0 };

    juce::String getName() const { return description.name.isNotEmpty() ? description.name
                                                                         : (instance ? instance->getName() : juce::String()); }
};

//==============================================================================
enum class AutomixMode { Auto = 0, Manual, Mute };

/** Um rack: entrada (A ou B) -> ganho de entrada -> 8 plugins em série -> automix
    -> ganho de saída -> compensação de latência -> saídas A e B.
    Campos atômicos: qualquer thread. name/colour/owned: thread de mensagens. */
struct Rack
{
    // ---- configuração (atômicos: lidos pela thread de áudio) ----
    std::atomic<bool>  used      { false };
    std::atomic<int>   inA { -1 }, inB { -1 }, outA { -1 }, outB { -1 }; // IOSel::encode()
    std::atomic<bool>  useInB    { false };   // false = entrada A, true = entrada B
    std::atomic<bool>  outBOn    { false };   // manda também para a saída B
    std::atomic<float> inGainDb  { 0.0f };
    std::atomic<float> outGainDb { 0.0f };
    std::atomic<bool>  on        { true };    // false = todos os plugins em bypass
    std::atomic<bool>  mute      { false };
    std::atomic<PluginSlot*> slots[slotsPerRack] {};
    std::atomic<int>   delaySamples { 0 };    // calculado pelo motor (latency groups)

    // ---- automix (divisão de ganho) ----
    std::atomic<bool>  automixOn     { false };
    std::atomic<int>   automixMode   { (int) AutomixMode::Auto };
    std::atomic<float> automixWeightDb { 0.0f };
    std::atomic<float> automixGain   { 1.0f };   // ganho aplicado (para o medidor)

    // ---- DUCKER / SOLO / ANTI-MIC (LiveTools) ----
    std::atomic<int>   duckRole { 0 };            // 0 nada, 1 VOZ (dispara), 2 ABAIXA
    std::atomic<bool>  solo { false };
    std::atomic<int>   afbMode { 0 };             // 0 OFF, 1 LIVE (detecta e corta), 2 FIXO (só mantém os cortes)
    std::atomic<float> notchFreq[8] {};           // 0 = livre
    std::atomic<float> notchGainDb[8] {};         // 0 = sem corte

    // ---- BANDA AUTO (BandAuto.h) ----
    std::atomic<bool>  bandLock { false };        // TRAVAR: o BANDA AUTO não mexe neste rack
    std::atomic<bool>  bandHasRef { false };      // tem referência aprendida
    std::atomic<float> bandRefLevelDb { 0.0f };   // referência: loudness
    std::atomic<float> bandRefTone[6] {};         // referência: timbre (6 faixas)
    std::atomic<float> bandGainDb { 0.0f };       // correção de volume pedida pela análise
    std::atomic<float> bandEqDb[6] {};            // correção de EQ pedida pela análise
    std::atomic<bool>  bandActive { false };      // está tocando agora (para a tela)

    // ---- medidores ----
    std::atomic<float> inPeak[2]  { 0.0f, 0.0f };
    std::atomic<float> outPeak[2] { 0.0f, 0.0f };
    std::atomic<bool>  clipIn { false }, clipOut { false };

    // ---- thread de mensagens ----
    juce::String name;
    juce::Colour colour { 0xff3a3f47 };
    int latencyGroup = 0;   // 0 = nenhum, 1..16
    int linkGroup = 0;      // 0 = nenhum, 1..16
    std::unique_ptr<PluginSlot> owned[slotsPerRack];

    IOSel getInA() const  { return IOSel::decode (inA.load()); }
    IOSel getInB() const  { return IOSel::decode (inB.load()); }
    IOSel getOutA() const { return IOSel::decode (outA.load()); }
    IOSel getOutB() const { return IOSel::decode (outB.load()); }
    int numChannels() const { return juce::jmax (1, (useInB.load() ? getInB() : getInA()).numChannels()); }
    int countPlugins() const { int n = 0; for (auto& s : owned) n += s != nullptr; return n; }

    // ---- audio-thread only ----
    float lastInGain = 1.0f, lastOutGain = 1.0f, lastAmGain = 1.0f;
    float amEnvelope = 0.0f;
    float lastDuck = 1.0f;
    struct NotchState { float f = 0.0f, g = 0.0f, c[5] { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f }, z1[2] {}, z2[2] {}; };
    NotchState notch[8];
    NotchState bandEq[6];                         // EQ do BANDA AUTO (f = 1 quando os coeficientes valem)
    float bandCurGainDb = 0.0f, bandCurEqDb[6] {}, lastBandGain = 1.0f;
    static constexpr int afbRingSize = 8192;      // últimas amostras para o detector de microfonia
    float afbRing[afbRingSize] {};
    std::atomic<int> afbWrite { 0 };
    juce::AudioBuffer<float> delayLine;   // 2 x maxDelaySamples (alocado no prepare)
    int delayWrite = 0;
};

} // namespace mav
