// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Rack.h"
#include "SoloMonitor.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <vector>
#include <functional>

namespace mav
{

/** Relógio para os plugins (BPM do show). Os plugins de delay/modulação sincronizam com ele. */
class HostPlayHead : public juce::AudioPlayHead
{
public:
    std::atomic<double> bpm { 120.0 };
    juce::int64 samplePos = 0;   // audio-thread
    double sampleRate = 48000.0; // audio-thread

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        const double b = bpm.load (std::memory_order_relaxed);
        const double seconds = (double) samplePos / sampleRate;
        const double ppq = seconds * b / 60.0;
        info.setBpm (b);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setTimeInSamples (samplePos);
        info.setTimeInSeconds (seconds);
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
        info.setIsPlaying (true);
        return info;
    }
};

//==============================================================================
/** Motor de áudio: 64 racks de 8 plugins.

    Regras de baixa latência:
     - o callback nunca aloca, nunca trava e nunca acessa disco;
     - plugins trocados por ponteiro atômico + "cemitério" (destruídos depois de 2 callbacks);
     - ganhos com rampa (sem estalos);
     - compensação de latência por grupo, com linhas de atraso pré-alocadas. */
class RackEngine : public juce::AudioIODeviceCallback,
                   private juce::MidiInputCallback,
                   private juce::Timer
{
public:
    RackEngine();
    ~RackEngine() override;

    //== Dispositivo ===========================================================
    juce::String initialiseDevice (const juce::XmlElement* savedState);
    void enableAllChannels();
    bool tryReopenDevice();
    juce::AudioDeviceManager&       getDeviceManager() noexcept { return deviceManager; }
    juce::AudioPluginFormatManager& getFormatManager() noexcept { return pluginFormats; }
    juce::KnownPluginList&          getKnownPlugins() noexcept  { return knownPlugins; }
    juce::StringArray getInputNames() const;
    juce::StringArray getOutputNames() const;

    //== Racks =================================================================
    Rack& getRack (int i) noexcept { return racks[(size_t) juce::jlimit (0, maxRacks - 1, i)]; }
    int getNumUsedRacks() const;
    void clearRack (int i);

    //== Plugins (thread de mensagens) =========================================
    /** Carrega (síncrono). Devolve mensagem de erro ou vazio. */
    juce::String loadPlugin (int rack, int slot, const juce::PluginDescription&, const juce::MemoryBlock* state = nullptr);
    void insertPlugin (int rack, int slot, std::unique_ptr<juce::AudioPluginInstance>, const juce::PluginDescription&,
                       const juce::MemoryBlock* state = nullptr);
    void removePlugin (int rack, int slot);
    void movePlugin (int rack, int fromSlot, int toSlot);
    PluginSlot* getSlot (int rack, int slot) const;
    void refreshRackChannels (int rack); // chamado quando a entrada muda mono<->estéreo
    int getRackLatency (int rack) const;
    /** Chamado antes de um plugin sair do slot (a UI fecha a janela do editor). */
    std::function<void (int rack, int slot)> onSlotWillChange;

    //== Latência ==============================================================
    struct LatencyGroup
    {
        float amount = 0.0f; int units = 0;   // atraso extra; units: 0 amostras, 1 ms, 2 metros
        bool on = true;                       // desligado = racks do grupo sem compensação
        bool autoAlign = true;                // Auto = alinha pela maior latência do grupo; Manual = só o atraso extra
        juce::String name;                    // vazio = "Latency Group N"
    };
    LatencyGroup latencyGroups[numLatencyGroups];
    /** O que um link group liga entre os racks do grupo. */
    struct LinkGroup
    {
        bool on = true;
        juce::String name;
        bool gain = true;      // IN/OUT gain e automix
        bool mute = true;      // MUTE e ON do rack
        bool plugins = true;   // bypass e parâmetros dos plugins iguais no mesmo slot
    };
    LinkGroup linkGroups[numLinkGroups];
    int latencyGroupsShown = numLatencyGroups, linkGroupsShown = numLinkGroups; // linhas visíveis na PATCH (+ / -)
    void updateDelays(); // recalcula atrasos dos grupos (thread de mensagens)
    int groupDelaySamples (int group) const;

    //== Automix ===============================================================
    std::atomic<bool> automixEnabled { true };

    //== SETUP > SETTINGS ======================================================
    std::atomic<float> clipLevel { 0.999f };   // pico que acende o clip (linear)
    int clipHoldMs = 2000;                     // 0 = o clip fica até clicar no medidor
    bool alignAllRacks = false;                // alinha todos os racks pela maior latência
    float speedOfSound = 343.0f;               // m/s (latency groups em metros)
    juce::uint32 clipSeenIn[maxRacks] {}, clipSeenOut[maxRacks] {};

    //== DUCKER: quando os racks VOZ passam do limiar, os racks ABAIXA baixam ===
    std::atomic<bool>  duckerOn { false };
    std::atomic<float> duckDepthDb { -12.0f }, duckThreshDb { -40.0f }, duckAttackMs { 15.0f }, duckReleaseMs { 600.0f }, duckHoldMs { 400.0f };
    std::atomic<float> duckGain { 1.0f };         // ganho atual dos racks ABAIXA (medidor)
    std::atomic<float> duckTriggerPeak { 0.0f };  // pico da voz (medidor, a UI zera)

    //== SOLO: racks com SOLO vão para uma saída de fone =======================
    std::atomic<int>   soloOut { -1 };            // IOSel::encode()
    std::atomic<bool>  soloPre { true };          // true = PFL (antes dos plugins), false = AFL (depois do fader)
    std::atomic<float> soloLevelDb { 0.0f };
    std::atomic<float> soloPeak { 0.0f };
    SoloMonitor soloMonitor;                     // SOLO no fone do próprio computador
    bool anySolo() const;
    void clearSolo();

    //== ANTI-MIC: detecta microfonia e corta com filtros estreitos ============
    std::atomic<int>   afbSensitivity { 1 };      // 0 baixa, 1 média, 2 alta
    std::atomic<float> afbMaxDepthDb { -18.0f };
    std::atomic<int>   afbEvents { 0 };           // conta os cortes (para a tela)
    void clearNotches (int rack);
    void clearLiveTools (int rack);   // papel no ducker, solo, anti-mic e cortes
    int countNotches (int rack) const;

    //== BANDA AUTO: segura a mix da banda igual à mix aprendida ===============
    std::atomic<bool>  bandAutoOn { false };
    std::atomic<int>   bandLearn { 0 };           // 0 parado, 1 aprendendo, 2 pedido para concluir
    std::atomic<float> bandLearnSeconds { 0.0f }; // tempo de aprendizado (para a tela)
    std::atomic<int>   bandLearnDone { 0 };       // conta os aprendizados concluídos (a tela atualiza)
    std::atomic<int>   bandLearnedRacks { 0 };    // quantos racks ganharam referência no último APRENDER
    void clearBandRefs();
    int countBandRefs() const;

    //== BPM / MIDI ============================================================
    HostPlayHead playHead;
    void setBpm (double b) { playHead.bpm = juce::jlimit (20.0, 300.0, b); }
    double getBpm() const  { return playHead.bpm.load(); }
    /** Mensagens MIDI recebidas (entregues na thread de mensagens). */
    std::function<void (const juce::MidiMessage&)> onMidi;
    void setMidiInputsEnabled (const juce::StringArray& identifiers);
    juce::StringArray enabledMidiInputs;
    std::atomic<bool> midiActivity { false };

    //== Estatísticas ==========================================================
    double getSampleRate() const noexcept { return sampleRate.load(); }
    int getBufferSize() const noexcept    { return blockSize.load(); }
    double getRoundTripLatencyMs() const;
    int getXRunCount() const;
    double getCpuUsage() const            { return deviceManager.getCpuUsage(); }
    bool isDeviceRunning() const;
    juce::String getDeviceDescription() const;

    std::atomic<float> masterOutPeak { 0.0f };

    //== AudioIODeviceCallback =================================================
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

    void waitForAudioThread();

private:
    void processChunk (const float* const* in, int numIn, float* const* out, int numOut, int offset, int n) noexcept;
    void preparePlugin (PluginSlot&) const;
    void configureLayout (juce::AudioPluginInstance&, PluginSlot&, int rackChannels) const;
    void retire (std::unique_ptr<PluginSlot>);
    void timerCallback() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager pluginFormats;
    juce::KnownPluginList knownPlugins;

    Rack racks[maxRacks];

    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<int>    blockSize { 256 };
    std::atomic<juce::uint64> callbackCounter { 0 };
    std::atomic<bool>   running { false };

    static constexpr int maxFxChannels = 16;
    static constexpr int maxDeviceChannels = 256;
    juce::AudioBuffer<float> work;
    juce::MidiBuffer midiBuffer;
    int maxChunk = 512;
    int inputMap[maxDeviceChannels];
    int outputMap[maxDeviceChannels];
    float amPower[maxRacks] {};
    float duckCur = 1.0f; int duckHoldLeft = 0;
    juce::AudioBuffer<float> soloBus;
    class AfbAnalyzer;
    class BandAnalyzer;
    std::unique_ptr<BandAnalyzer> bandAnalyzer;
    std::unique_ptr<AfbAnalyzer> afbAnalyzer;   // por último: para antes de tudo

    struct Retired { std::unique_ptr<PluginSlot> slot; juce::uint64 stamp; };
    std::vector<Retired> graveyard;

    // MIDI: FIFO lock-free da thread MIDI para a thread de mensagens
    juce::AbstractFifo midiFifo { 256 };
    juce::uint32 midiData[256] {};
    int lastLatencyCheck = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackEngine)
};

} // namespace mav
