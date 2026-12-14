// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>

namespace mav
{

// Segunda saída de áudio só para o SOLO: o fone/alto-falante do próprio computador
// (Windows Audio), tocando junto com a interface principal (ASIO).
// O áudio passa por um buffer sem trava; diferença de relógio/taxa entre os dois
// aparelhos é compensada com uma reamostragem bem leve.
class SoloMonitor : private juce::AudioIODeviceCallback
{
public:
    SoloMonitor() { ring.setSize (2, ringSize); ring.clear(); }
    ~SoloMonitor() override { close(); }

    // Saídas do Windows disponíveis (nomes como "Alto-falantes (Realtek(R) Audio)")
    static juce::StringArray deviceNames()
    {
        auto t = makeType();
        if (t == nullptr) return {};
        t->scanForDevices();
        return t->getDeviceNames (false);
    }

    // abre (ou troca) o aparelho; nome vazio = desligar. Só na thread da interface.
    bool open (const juce::String& name, double engineRate, juce::String& error)
    {
        close();
        if (name.isEmpty()) return true;
        type = makeType();
        if (type == nullptr) { error = "Windows Audio indisponível"_t; return false; }
        type->scanForDevices();
        auto names = type->getDeviceNames (false);
        juce::String use = name;
        if (! names.contains (use))
        {
            // nome mudou (ex.: outra porta USB): procura pelo começo do nome
            use = {};
            for (auto& n : names) if (n.startsWithIgnoreCase (name.upToFirstOccurrenceOf ("(", false, false).trim())) { use = n; break; }
            if (use.isEmpty()) { error = "Saída \""_t + name + "\" não encontrada"_t; return false; }
        }
        device.reset (type->createDevice (use, {}));
        if (device == nullptr) { error = "Não foi possível abrir \""_t + use + "\""; return false; }

        juce::BigInteger outs; outs.setRange (0, 2, true);
        double rate = engineRate > 0 ? engineRate : 48000.0;
        auto rates = device->getAvailableSampleRates();
        if (! rates.isEmpty() && ! rates.contains (rate)) rate = rates.contains (48000.0) ? 48000.0 : rates.getLast();
        error = device->open ({}, outs, rate, device->getDefaultBufferSize());
        if (error.isNotEmpty()) { device.reset(); return false; }

        inRate = engineRate > 0 ? engineRate : rate;
        outRate = device->getCurrentSampleRate();
        fifo.reset();
        priming = true;
        for (auto& i : interp) i.reset();
        openedName = use;
        active.store (true);
        device->start (this);
        return true;
    }

    void close()
    {
        active.store (false);
        if (device != nullptr) { device->stop(); device->close(); device.reset(); }
        openedName = {};
    }

    void setEngineRate (double r) { if (r > 0) inRate = r; }
    bool isOpen() const { return active.load(); }
    juce::String getOpenName() const { return openedName; }
    int getUnderruns() const { return underruns.load(); }

    // chamado no callback de áudio principal
    void push (const float* l, const float* r, int n) noexcept
    {
        if (! active.load (std::memory_order_relaxed)) return;
        lastPush.store (n, std::memory_order_relaxed);
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) { ring.copyFrom (0, s1, l, n1); ring.copyFrom (1, s1, r, n1); }
        if (n2 > 0) { ring.copyFrom (0, s2, l + n1, n2); ring.copyFrom (1, s2, r + n1, n2); }
        fifo.finishedWrite (n1 + n2);
    }

private:
    static std::unique_ptr<juce::AudioIODeviceType> makeType()
    {
       #if JUCE_WINDOWS
        return std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared));
       #elif JUCE_MAC
        return std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
       #else
        return {};
       #endif
    }

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
        if (numOut <= 0 || n <= 0 || n > maxOut) return;

        const double baseRatio = inRate.load() / juce::jmax (1.0, outRate.load());
        const int block = juce::jmax (64, lastPush.load (std::memory_order_relaxed));
        const int target = 2 * block + (int) std::ceil (n * baseRatio) + 64;
        int fill = fifo.getNumReady();

        if (priming)
        {
            if (fill < target) return;
            priming = false;
        }
        if (fill > target * 4)                   // atrasou demais: joga fora o excesso
        {
            fifo.finishedRead (fill - target);
            fill = target;
        }
        // corrige o relógio devagar (no máximo 0,2%) para manter o buffer no alvo
        const double adj = 1.0 + juce::jlimit (-0.002, 0.002, (fill - target) / (double) target * 0.004);
        const double ratio = baseRatio * adj;
        const int need = (int) std::ceil (n * ratio) + 8;
        if (fill < need) { priming = true; ++underruns; return; }

        int s1, n1, s2, n2;
        fifo.prepareToRead (need, s1, n1, s2, n2);
        for (int c = 0; c < 2; ++c)
        {
            float* t = temp[c];
            juce::FloatVectorOperations::copy (t, ring.getReadPointer (c, s1), n1);
            if (n2 > 0) juce::FloatVectorOperations::copy (t + n1, ring.getReadPointer (c, s2), n2);
        }
        int used = 0;
        for (int c = 0; c < 2; ++c)
            used = interp[c].process (ratio, temp[c], outTmp[c], n);
        if (numOut == 1)
        {   // aparelho mono: soma L+R
            if (out[0] != nullptr)
            {
                juce::FloatVectorOperations::addWithMultiply (out[0], outTmp[0], 0.5f, n);
                juce::FloatVectorOperations::addWithMultiply (out[0], outTmp[1], 0.5f, n);
            }
        }
        else
            for (int c = 0; c < 2; ++c)
                if (out[c] != nullptr) juce::FloatVectorOperations::copy (out[c], outTmp[c], n);
        fifo.finishedRead (juce::jlimit (0, need, used));
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { outRate = d->getCurrentSampleRate(); }
    void audioDeviceStopped() override {}

    static constexpr int ringSize = 32768, maxOut = 8192, maxIn = maxOut * 2 + 64;
    juce::AbstractFifo fifo { ringSize };
    juce::AudioBuffer<float> ring;
    float temp[2][maxIn] {};
    float outTmp[2][maxOut] {};
    juce::LagrangeInterpolator interp[2];
    std::unique_ptr<juce::AudioIODeviceType> type;
    std::unique_ptr<juce::AudioIODevice> device;
    std::atomic<bool> active { false };
    std::atomic<int> lastPush { 256 }, underruns { 0 };
    std::atomic<double> inRate { 44100.0 }, outRate { 48000.0 };
    bool priming = true;
    juce::String openedName;
};

} // namespace mav
