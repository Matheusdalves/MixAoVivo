// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "RackEngine.h"
#include "AuInfo.h"
#include "LiveTools.h"
#include <juce_dsp/juce_dsp.h>

namespace mav
{

//==============================================================================
/** Thread do ANTI-MIC: a cada 50 ms olha o espectro dos racks em LIVE e,
    quando um tom puro insiste (microfonia), põe/aprofunda um corte estreito nele. */
class RackEngine::AfbAnalyzer : public juce::Thread
{
public:
    explicit AfbAnalyzer (RackEngine& e) : juce::Thread ("MixAoVivo AntiMic"), engine (e) { startThread (juce::Thread::Priority::low); }
    ~AfbAnalyzer() override { stopThread (2000); }

    void run() override
    {
        while (! threadShouldExit())
        {
            wait (50);
            for (int i = 0; i < maxRacks && ! threadShouldExit(); ++i)
            {
                auto& r = engine.racks[i];
                if (! r.used.load() || r.afbMode.load() != LiveTools::AfbLive) { cands[i] = {}; continue; }
                analyse (i, r);
            }
        }
    }

private:
    static constexpr int order = 12, N = 1 << order;
    struct Cand { float bin = -1.0f; int count = 0; int missing = 0; };
    RackEngine& engine;
    juce::dsp::FFT fft { order };
    juce::HeapBlock<float> buf { (size_t) N * 2 }, win { (size_t) N }, mag { (size_t) N / 2 };
    Cand cands[maxRacks];
    bool winReady = false;

    void analyse (int index, Rack& r)
    {
        if (! winReady)
        {
            for (int k = 0; k < N; ++k) win[k] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * k / (N - 1));
            winReady = true;
        }
        const int w = r.afbWrite.load (std::memory_order_acquire);
        double rms = 0.0;
        for (int k = 0; k < N; ++k)
        {
            const float x = r.afbRing[(w - N + k + Rack::afbRingSize) % Rack::afbRingSize];
            rms += (double) x * x;
            buf[k] = x * win[k];
        }
        for (int k = N; k < 2 * N; ++k) buf[k] = 0.0f;
        auto& c = cands[index];
        if (std::sqrt (rms / N) < 0.001) { c = {}; return; }   // abaixo de -60 dBFS: nada a fazer

        fft.performFrequencyOnlyForwardTransform (buf.get(), true);
        const float norm = 4.0f / (float) N;   // seno de amplitude 1 (janela Hann) -> 0 dBFS
        for (int k = 0; k < N / 2; ++k) mag[k] = 20.0f * std::log10 (buf[k] * norm + 1.0e-9f);

        const double sr = engine.sampleRate.load();
        const auto S = LiveTools::sensitivity (engine.afbSensitivity.load());
        const float b = LiveTools::findFeedbackPeak (mag.get(), N / 2, sr, N, engine.afbSensitivity.load());
        if (b < 0.0f || (c.bin >= 0.0f && std::abs (b - c.bin) > 2.0f))
        {
            if (b >= 0.0f) { c.bin = b; c.count = 1; c.missing = 0; }
            else if (++c.missing > 2) c = {};
            return;
        }
        c.bin = b; c.missing = 0;
        if (++c.count < S.frames) return;

        c = {};
        const float freq = (float) (b * sr / N);
        placeNotch (index, r, freq);
    }

    void placeNotch (int index, Rack& r, float freq)
    {
        const float maxDepth = juce::jlimit (-30.0f, -3.0f, engine.afbMaxDepthDb.load());
        int slot = -1;
        for (int k = 0; k < LiveTools::maxNotches; ++k)
        {
            const float f = r.notchFreq[k].load();
            if (f > 0.0f && std::abs (std::log2 (freq / f)) < 1.0f / 24.0f) { slot = k; break; }   // mesmo corte (meio semitom)
        }
        if (slot >= 0)
        {
            const float g = juce::jmax (maxDepth, r.notchGainDb[slot].load() - 3.0f);
            r.notchGainDb[slot] = g;
            juce::Logger::writeToLog ("ANTI-MIC rack " + juce::String (index + 1) + ": " + juce::String (freq, 0) + " Hz aprofundado para " + juce::String (g, 0) + " dB");
        }
        else
        {
            for (int k = 0; k < LiveTools::maxNotches && slot < 0; ++k)
                if (r.notchFreq[k].load() <= 0.0f) slot = k;
            if (slot < 0)   // cheio: troca o corte mais raso
            {
                slot = 0;
                for (int k = 1; k < LiveTools::maxNotches; ++k)
                    if (r.notchGainDb[k].load() > r.notchGainDb[slot].load()) slot = k;
            }
            r.notchGainDb[slot] = 0.0f;
            r.notchFreq[slot] = freq;
            r.notchGainDb[slot] = juce::jmax (maxDepth, -6.0f);
            juce::Logger::writeToLog ("ANTI-MIC rack " + juce::String (index + 1) + ": corte em " + juce::String (freq, 0) + " Hz");
        }
        engine.afbEvents.fetch_add (1);
    }
};

//==============================================================================
bool RackEngine::anySolo() const
{
    for (auto& r : racks) if (r.used.load() && r.solo.load()) return true;
    return false;
}

void RackEngine::clearSolo()
{
    for (auto& r : racks) r.solo = false;
}

void RackEngine::clearNotches (int rack)
{
    auto& r = getRack (rack);
    for (int k = 0; k < LiveTools::maxNotches; ++k) { r.notchGainDb[k] = 0.0f; r.notchFreq[k] = 0.0f; }
}

void RackEngine::clearLiveTools (int rack)
{
    auto& r = getRack (rack);
    r.duckRole = 0; r.solo = false; r.afbMode = 0;
    clearNotches (rack);
}

int RackEngine::countNotches (int rack) const
{
    int n = 0;
    for (auto& g : racks[juce::jlimit (0, maxRacks - 1, rack)].notchGainDb) n += g.load() < -0.1f ? 1 : 0;
    return n;
}

RackEngine::RackEngine()
{
    pluginFormats.addDefaultFormats();
    for (auto& m : inputMap)  m = -1;
    for (auto& m : outputMap) m = -1;

    for (int i = 0; i < maxRacks; ++i)
        racks[i].name = "Rack " + juce::String (i + 1);

    deviceManager.addMidiInputDeviceCallback ({}, this);
    startTimer (40);
    afbAnalyzer = std::make_unique<AfbAnalyzer> (*this);
}

RackEngine::~RackEngine()
{
    afbAnalyzer.reset();
    stopTimer();
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();

    for (auto& r : racks)
        for (int s = 0; s < slotsPerRack; ++s)
        {
            r.slots[s] = nullptr;
            r.owned[s].reset();
        }
    graveyard.clear();
}

//==============================================================================
juce::String RackEngine::initialiseDevice (const juce::XmlElement* savedState)
{
    auto error = deviceManager.initialise (maxDeviceChannels, maxDeviceChannels, savedState, true);

    if (savedState == nullptr)
    {
       #if JUCE_WINDOWS
        for (auto* type : deviceManager.getAvailableDeviceTypes())
            if (type->getTypeName() == "ASIO")
            {
                type->scanForDevices();
                if (type->getDeviceNames().size() > 0)
                    deviceManager.setCurrentAudioDeviceType ("ASIO", true);
                break;
            }
       #endif

        if (auto* device = deviceManager.getCurrentAudioDevice())
        {
            auto setup = deviceManager.getAudioDeviceSetup();
            int best = device->getDefaultBufferSize();
            for (auto size : device->getAvailableBufferSizes())
                if (size >= 64) { best = size; break; }
            setup.bufferSize = best;
            deviceManager.setAudioDeviceSetup (setup, true);
        }
        enableAllChannels();
    }

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        juce::Logger::writeToLog ("Driver " + type->getTypeName() + " | entradas: "
                                  + type->getDeviceNames (true).joinIntoString (", ")
                                  + " | saídas: "_t + type->getDeviceNames (false).joinIntoString (", "));
    }
    if (error.isNotEmpty())
        juce::Logger::writeToLog ("Erro ao abrir áudio: "_t + error);
    juce::Logger::writeToLog ("Aberto: " + getDeviceDescription());

    deviceManager.addAudioCallback (this);
    return error;
}

juce::String RackEngine::getDeviceDescription() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice())
        return deviceManager.getCurrentAudioDeviceType() + " / " + d->getName() + " | "
               + juce::String (d->getCurrentSampleRate(), 0) + " Hz, buffer " + juce::String (d->getCurrentBufferSizeSamples());
    return "Nenhum dispositivo aberto";
}

bool RackEngine::tryReopenDevice()
{
    if (deviceManager.getCurrentAudioDevice() != nullptr)
        return true;

    deviceManager.restartLastAudioDevice();
    if (deviceManager.getCurrentAudioDevice() == nullptr)
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        deviceManager.setAudioDeviceSetup (setup, true);
    }

    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        enableAllChannels();
        juce::Logger::writeToLog ("Interface reconectada: " + d->getName());
        return true;
    }
    return false;
}

void RackEngine::enableAllChannels()
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.useDefaultOutputChannels = false;
        setup.inputChannels.clear();
        setup.outputChannels.clear();
        setup.inputChannels.setRange (0, juce::jmin (maxDeviceChannels, device->getInputChannelNames().size()), true);
        setup.outputChannels.setRange (0, juce::jmin (maxDeviceChannels, device->getOutputChannelNames().size()), true);
        deviceManager.setAudioDeviceSetup (setup, true);
    }
}

juce::StringArray RackEngine::getInputNames() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice()) return d->getInputChannelNames();
    return {};
}

juce::StringArray RackEngine::getOutputNames() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice()) return d->getOutputChannelNames();
    return {};
}

bool RackEngine::isDeviceRunning() const
{
    auto* d = deviceManager.getCurrentAudioDevice();
    return d != nullptr && d->isPlaying() && running.load();
}

double RackEngine::getRoundTripLatencyMs() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        const auto sr = d->getCurrentSampleRate();
        if (sr > 0)
            return 1000.0 * (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples()) / sr;
    }
    return 0.0;
}

int RackEngine::getXRunCount() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice())
        return juce::jmax (0, d->getXRunCount());
    return 0;
}

//==============================================================================
int RackEngine::getNumUsedRacks() const
{
    int n = 0;
    for (auto& r : racks) n += r.used.load() ? 1 : 0;
    return n;
}

void RackEngine::clearRack (int i)
{
    auto& r = getRack (i);
    for (int s = 0; s < slotsPerRack; ++s)
        removePlugin (i, s);
    r.used = false;
    r.inA = -1; r.inB = -1; r.outA = -1; r.outB = -1;
    r.useInB = false; r.outBOn = false;
    r.inGainDb = 0.0f; r.outGainDb = 0.0f;
    r.on = true; r.mute = false;
    r.automixOn = false; r.automixMode = (int) AutomixMode::Auto; r.automixWeightDb = 0.0f;
    r.solo = false;   // DUCKER/ANTI-MIC valem para o show inteiro: não mudam com recall (veja clearLiveTools)
    r.name = "Rack " + juce::String (i + 1);
    r.colour = juce::Colour (0xff3a3f47);
    r.latencyGroup = 0;
    r.linkGroup = 0;
    updateDelays();
}

//==============================================================================
void RackEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const auto sr = device->getCurrentSampleRate();
    const auto bs = device->getCurrentBufferSizeSamples();
    sampleRate = sr;
    blockSize = bs;
    soloMonitor.setEngineRate (sr);
    maxChunk = juce::jmax (64, bs);
    playHead.sampleRate = sr;

    work.setSize (maxFxChannels, maxChunk, false, true, false);
    soloBus.setSize (2, maxChunk, false, true, false);
    duckCur = 1.0f; duckHoldLeft = 0;
    midiBuffer.ensureSize (4096);

    for (auto& m : inputMap)  m = -1;
    for (auto& m : outputMap) m = -1;
    const auto activeIn = device->getActiveInputChannels();
    const auto activeOut = device->getActiveOutputChannels();
    for (int ch = 0, idx = 0; ch < maxDeviceChannels; ++ch) if (activeIn[ch])  inputMap[ch] = idx++;
    for (int ch = 0, idx = 0; ch < maxDeviceChannels; ++ch) if (activeOut[ch]) outputMap[ch] = idx++;

    for (int i = 0; i < maxRacks; ++i)
    {
        auto& r = racks[i];
        if (r.delayLine.getNumSamples() != maxDelaySamples)
            r.delayLine.setSize (2, maxDelaySamples, false, true, false);
        r.delayLine.clear();
        r.delayWrite = 0;
        r.lastInGain = r.lastOutGain = 0.0f;
        r.lastAmGain = 1.0f;
        r.amEnvelope = 0.0f;
        r.lastDuck = 1.0f;
        for (auto& ns : r.notch) ns = {};
        for (auto& s : r.owned)
            if (s != nullptr)
                preparePlugin (*s);
    }

    updateDelays();
    running = true;
}

void RackEngine::audioDeviceStopped()
{
    running = false;
    for (auto& r : racks)
        for (auto& s : r.owned)
            if (s != nullptr && s->instance != nullptr)
                s->instance->releaseResources();
}

void RackEngine::preparePlugin (PluginSlot& slot) const
{
    if (auto* p = slot.instance.get())
    {
        p->setNonRealtime (false);
        p->setRateAndBufferSizeDetails (sampleRate.load(), maxChunk);
        p->prepareToPlay (sampleRate.load(), maxChunk);
        slot.latency = p->getLatencySamples();
    }
}

//==============================================================================
void RackEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                                   float* const* out, int numOut,
                                                   int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::clear (out[ch], numSamples);

    for (int offset = 0; offset < numSamples;)
    {
        const int n = juce::jmin (numSamples - offset, maxChunk);
        processChunk (in, numIn, out, numOut, offset, n);
        offset += n;
        playHead.samplePos += n;
    }

    callbackCounter.fetch_add (1, std::memory_order_release);
}

static inline const float* inputPtr (const float* const* in, int numIn, const int* map, int phys, int offset) noexcept
{
    if (! juce::isPositiveAndBelow (phys, 256)) return nullptr;
    const int idx = map[phys];
    return (juce::isPositiveAndBelow (idx, numIn) && in[idx] != nullptr) ? in[idx] + offset : nullptr;
}

static inline float* outputPtr (float* const* out, int numOut, const int* map, int phys, int offset) noexcept
{
    if (! juce::isPositiveAndBelow (phys, 256)) return nullptr;
    const int idx = map[phys];
    return (juce::isPositiveAndBelow (idx, numOut) && out[idx] != nullptr) ? out[idx] + offset : nullptr;
}

void RackEngine::processChunk (const float* const* in, int numIn, float* const* out, int numOut,
                               int offset, int n) noexcept
{
    const double sr = sampleRate.load (std::memory_order_relaxed);
    const bool amGlobal = automixEnabled.load (std::memory_order_relaxed);

    //== Passo 1: automix (divisão de ganho, como um automixer de microfones) ===
    // ganho_i = sqrt (peso_i * potência_i / soma (peso_j * potência_j))
    if (amGlobal)
    {
        const float coeff = 1.0f - std::exp (-(float) n / (float) (sr * 0.012)); // ~12 ms
        float total = 0.0f;
        int numAuto = 0;

        for (int i = 0; i < maxRacks; ++i)
        {
            auto& r = racks[i];
            amPower[i] = 0.0f;
            if (! r.used.load (std::memory_order_relaxed) || ! r.automixOn.load (std::memory_order_relaxed)
                || r.automixMode.load (std::memory_order_relaxed) != (int) AutomixMode::Auto)
                continue;

            const auto sel = IOSel::decode ((r.useInB.load (std::memory_order_relaxed) ? r.inB : r.inA).load (std::memory_order_relaxed));
            float ms = 0.0f;
            for (int c = 0; c < sel.numChannels(); ++c)
                if (auto* src = inputPtr (in, numIn, inputMap, sel.channel + c, offset))
                {
                    float sum = 0.0f;
                    for (int k = 0; k < n; ++k) sum += src[k] * src[k];
                    ms += sum / (float) n;
                }
            const float g = juce::Decibels::decibelsToGain (r.inGainDb.load (std::memory_order_relaxed));
            ms *= g * g;
            r.amEnvelope += coeff * (ms - r.amEnvelope);
            amPower[i] = r.amEnvelope * juce::Decibels::decibelsToGain (r.automixWeightDb.load (std::memory_order_relaxed) * 2.0f);
            total += amPower[i];
            ++numAuto;
        }

        // Silêncio geral (abaixo de ~-70 dBFS): mantém os ganhos anteriores (last mic hold)
        const bool hold = total < 1.0e-7f;
        for (int i = 0; i < maxRacks; ++i)
        {
            auto& r = racks[i];
            if (! r.used.load (std::memory_order_relaxed))
                continue;
            float target = 1.0f;
            if (r.automixOn.load (std::memory_order_relaxed))
            {
                const int mode = r.automixMode.load (std::memory_order_relaxed);
                if (mode == (int) AutomixMode::Mute)        target = 0.0f;
                else if (mode == (int) AutomixMode::Manual) target = 1.0f;
                else if (hold)                              target = r.automixGain.load (std::memory_order_relaxed);
                else                                        target = numAuto > 0 ? std::sqrt (amPower[i] / total) : 1.0f;
            }
            r.automixGain.store (target, std::memory_order_relaxed);
        }
    }

    //== Passo 1b: DUCKER ======================================================
    {
        float trig = 0.0f;
        const bool on = duckerOn.load (std::memory_order_relaxed);
        if (on)
            for (int i = 0; i < maxRacks; ++i)
            {
                auto& r = racks[i];
                if (! r.used.load (std::memory_order_relaxed) || r.duckRole.load (std::memory_order_relaxed) != LiveTools::DuckVoice
                    || r.mute.load (std::memory_order_relaxed))
                    continue;
                const auto sel = IOSel::decode ((r.useInB.load (std::memory_order_relaxed) ? r.inB : r.inA).load (std::memory_order_relaxed));
                const float g = juce::Decibels::decibelsToGain (r.inGainDb.load (std::memory_order_relaxed), -96.0f);
                for (int c = 0; c < sel.numChannels(); ++c)
                    if (auto* src = inputPtr (in, numIn, inputMap, sel.channel + c, offset))
                    {
                        const auto mm = juce::FloatVectorOperations::findMinAndMax (src, n);
                        trig = juce::jmax (trig, juce::jmax (-mm.getStart(), mm.getEnd()) * g);
                    }
            }
        if (trig > duckTriggerPeak.load (std::memory_order_relaxed)) duckTriggerPeak.store (trig, std::memory_order_relaxed);

        const bool above = on && juce::Decibels::gainToDecibels (trig, -100.0f) > duckThreshDb.load (std::memory_order_relaxed);
        if (above) duckHoldLeft = (int) (duckHoldMs.load (std::memory_order_relaxed) * 0.001 * sr);
        else       duckHoldLeft = juce::jmax (0, duckHoldLeft - n);
        const float target = (on && duckHoldLeft > 0) ? juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 0.0f, duckDepthDb.load (std::memory_order_relaxed))) : 1.0f;
        const float ms = target < duckCur ? duckAttackMs.load (std::memory_order_relaxed) : duckReleaseMs.load (std::memory_order_relaxed);
        const float coeff = 1.0f - std::exp (-(float) n / (float) (sr * juce::jmax (1.0f, ms) * 0.001));
        duckCur += coeff * (target - duckCur);
        duckGain.store (duckCur, std::memory_order_relaxed);
    }

    const int soloEnc = soloOut.load (std::memory_order_relaxed);
    const bool soloPfl = soloPre.load (std::memory_order_relaxed);
    bool soloUsed = false;
    const bool soloPc = soloMonitor.isOpen();
    const bool soloAny = soloEnc >= 0 || soloPc;
    if (soloAny && soloBus.getNumSamples() >= n) soloBus.clear (0, n);
    auto addSolo = [&] (int w)
    {
        if (! soloAny || soloBus.getNumSamples() < n) return;
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::add (soloBus.getWritePointer (c), work.getReadPointer (juce::jmin (c, w - 1)), n);
        soloUsed = true;
    };

    //== Passo 2: cada rack ====================================================
    float masterPk = 0.0f;

    for (int i = 0; i < maxRacks; ++i)
    {
        auto& r = racks[i];
        if (! r.used.load (std::memory_order_relaxed))
            continue;

        const auto sel = IOSel::decode ((r.useInB.load (std::memory_order_relaxed) ? r.inB : r.inA).load (std::memory_order_relaxed));
        const int w = juce::jmax (1, sel.numChannels());

        // Entrada
        bool any = false;
        for (int c = 0; c < w; ++c)
        {
            auto* dst = work.getWritePointer (c);
            if (auto* src = sel.isValid() ? inputPtr (in, numIn, inputMap, sel.channel + c, offset) : nullptr)
            {
                juce::FloatVectorOperations::copy (dst, src, n);
                any = true;
            }
            else
                juce::FloatVectorOperations::clear (dst, n);
        }

        const float gIn = juce::Decibels::decibelsToGain (r.inGainDb.load (std::memory_order_relaxed), -96.0f);
        for (int c = 0; c < w; ++c)
            work.applyGainRamp (c, 0, n, r.lastInGain, gIn);
        r.lastInGain = gIn;

        for (int c = 0; c < 2; ++c)
        {
            const float pk = any ? work.getMagnitude (juce::jmin (c, w - 1), 0, n) : 0.0f;
            if (pk > r.inPeak[c].load (std::memory_order_relaxed)) r.inPeak[c].store (pk, std::memory_order_relaxed);
            if (pk >= clipLevel.load (std::memory_order_relaxed)) r.clipIn.store (true, std::memory_order_relaxed);
        }

        const bool soloed = r.solo.load (std::memory_order_relaxed);
        if (soloed && soloPfl) addSolo (w);   // PFL: antes dos plugins

        // Plugins
        if (r.on.load (std::memory_order_relaxed))
        {
            for (auto& slotPtr : r.slots)
            {
                auto* slot = slotPtr.load (std::memory_order_acquire);
                if (slot == nullptr || slot->bypassed.load (std::memory_order_relaxed))
                    continue;

                const int nc = juce::jlimit (1, maxFxChannels, slot->numChannels);
                if (w == 1 && nc >= 2)
                    juce::FloatVectorOperations::copy (work.getWritePointer (1), work.getReadPointer (0), n);
                for (int c = juce::jmax (w, (w == 1 && nc >= 2) ? 2 : w); c < nc; ++c)
                    juce::FloatVectorOperations::clear (work.getWritePointer (c), n);

                juce::AudioBuffer<float> view (work.getArrayOfWritePointers(), nc, n);
                midiBuffer.clear();
                slot->instance->processBlock (view, midiBuffer);

                if (w == 1 && slot->ioChannels >= 2)
                {
                    juce::FloatVectorOperations::add (work.getWritePointer (0), work.getReadPointer (1), n);
                    juce::FloatVectorOperations::multiply (work.getWritePointer (0), 0.5f, n);
                }
                else if (w == 2 && slot->ioChannels == 1)
                    juce::FloatVectorOperations::copy (work.getWritePointer (1), work.getReadPointer (0), n);
            }
        }

        // ANTI-MIC: cortes estreitos (LIVE ou FIXO) e amostras para o detector
        const int afb = r.afbMode.load (std::memory_order_relaxed);
        if (afb != LiveTools::AfbOff)
        {
            for (int k = 0; k < LiveTools::maxNotches; ++k)
            {
                auto& ns = r.notch[k];
                const float f = r.notchFreq[k].load (std::memory_order_relaxed);
                const float g = r.notchGainDb[k].load (std::memory_order_relaxed);
                if (f <= 0.0f || g > -0.1f) { ns.f = 0.0f; continue; }
                if (f != ns.f || g != ns.g)
                {
                    if (ns.f <= 0.0f) { ns.z1[0] = ns.z1[1] = ns.z2[0] = ns.z2[1] = 0.0f; }
                    LiveTools::peakingCoeffs (sr, f, g, LiveTools::notchQ, ns.c);
                    ns.f = f; ns.g = g;
                }
                for (int c = 0; c < juce::jmin (w, 2); ++c)
                {
                    auto* x = work.getWritePointer (c);
                    float z1 = ns.z1[c], z2 = ns.z2[c];
                    for (int s = 0; s < n; ++s)
                    {
                        const float in0 = x[s];
                        const float y = ns.c[0] * in0 + z1;
                        z1 = ns.c[1] * in0 - ns.c[3] * y + z2;
                        z2 = ns.c[2] * in0 - ns.c[4] * y;
                        x[s] = y;
                    }
                    ns.z1[c] = z1; ns.z2[c] = z2;
                }
            }
            if (afb == LiveTools::AfbLive)
            {
                int wp = r.afbWrite.load (std::memory_order_relaxed);
                const float* a = work.getReadPointer (0);
                const float* b = work.getReadPointer (juce::jmin (1, w - 1));
                for (int s = 0; s < n; ++s)
                {
                    r.afbRing[wp] = 0.5f * (a[s] + b[s]);
                    if (++wp == Rack::afbRingSize) wp = 0;
                }
                r.afbWrite.store (wp, std::memory_order_release);
            }
        }

        // DUCKER nos racks ABAIXA
        const float dk = r.duckRole.load (std::memory_order_relaxed) == LiveTools::DuckDucked ? duckCur : 1.0f;
        if (dk != 1.0f || r.lastDuck != 1.0f)
            for (int c = 0; c < w; ++c)
                work.applyGainRamp (c, 0, n, r.lastDuck, dk);
        r.lastDuck = dk;

        // Automix + ganho de saída + mute
        const float am = amGlobal ? r.automixGain.load (std::memory_order_relaxed) : 1.0f;
        for (int c = 0; c < w; ++c)
            work.applyGainRamp (c, 0, n, r.lastAmGain, am);
        r.lastAmGain = am;

        const float gOut = r.mute.load (std::memory_order_relaxed) ? 0.0f
                         : juce::Decibels::decibelsToGain (r.outGainDb.load (std::memory_order_relaxed), -96.0f);
        for (int c = 0; c < w; ++c)
            work.applyGainRamp (c, 0, n, r.lastOutGain, gOut);
        r.lastOutGain = gOut;

        // Compensação de latência / atraso do grupo
        const int d = juce::jlimit (0, maxDelaySamples - 1, r.delaySamples.load (std::memory_order_relaxed));
        if (d > 0 && r.delayLine.getNumSamples() == maxDelaySamples)
        {
            for (int c = 0; c < w; ++c)
            {
                auto* line = r.delayLine.getWritePointer (c);
                auto* x = work.getWritePointer (c);
                int wp = r.delayWrite;
                for (int k = 0; k < n; ++k)
                {
                    line[wp] = x[k];
                    int rp = wp - d; if (rp < 0) rp += maxDelaySamples;
                    x[k] = line[rp];
                    if (++wp == maxDelaySamples) wp = 0;
                }
            }
            r.delayWrite = (r.delayWrite + n) % maxDelaySamples;
        }

        if (soloed && ! soloPfl) addSolo (w);   // AFL: depois do fader

        for (int c = 0; c < 2; ++c)
        {
            const float pk = work.getMagnitude (juce::jmin (c, w - 1), 0, n);
            if (pk > r.outPeak[c].load (std::memory_order_relaxed)) r.outPeak[c].store (pk, std::memory_order_relaxed);
            if (pk >= clipLevel.load (std::memory_order_relaxed)) r.clipOut.store (true, std::memory_order_relaxed);
            masterPk = juce::jmax (masterPk, pk);
        }

        // Saídas A e B
        auto writeTo = [&] (int encoded)
        {
            const auto o = IOSel::decode (encoded);
            if (! o.isValid()) return;
            if (o.stereo)
            {
                for (int c = 0; c < 2; ++c)
                    if (auto* dst = outputPtr (out, numOut, outputMap, o.channel + c, offset))
                        juce::FloatVectorOperations::add (dst, work.getReadPointer (juce::jmin (c, w - 1)), n);
            }
            else if (auto* dst = outputPtr (out, numOut, outputMap, o.channel, offset))
            {
                if (w == 1) juce::FloatVectorOperations::add (dst, work.getReadPointer (0), n);
                else
                {
                    juce::FloatVectorOperations::addWithMultiply (dst, work.getReadPointer (0), 0.5f, n);
                    juce::FloatVectorOperations::addWithMultiply (dst, work.getReadPointer (1), 0.5f, n);
                }
            }
        };
        writeTo (r.outA.load (std::memory_order_relaxed));
        if (r.outBOn.load (std::memory_order_relaxed))
            writeTo (r.outB.load (std::memory_order_relaxed));
    }

    if (masterPk > masterOutPeak.load (std::memory_order_relaxed))
        masterOutPeak.store (masterPk, std::memory_order_relaxed);

    // SOLO -> saída de fone
    if (soloUsed)
    {
        const float g = juce::Decibels::decibelsToGain (soloLevelDb.load (std::memory_order_relaxed), -96.0f);
        soloBus.applyGain (0, n, g);
        const float pk = juce::jmax (soloBus.getMagnitude (0, 0, n), soloBus.getMagnitude (1, 0, n));
        if (pk > soloPeak.load (std::memory_order_relaxed)) soloPeak.store (pk, std::memory_order_relaxed);
        const auto o = IOSel::decode (soloEnc);
        if (soloEnc < 0) {}
        else if (o.stereo)
        {
            for (int c = 0; c < 2; ++c)
                if (auto* dst = outputPtr (out, numOut, outputMap, o.channel + c, offset))
                    juce::FloatVectorOperations::add (dst, soloBus.getReadPointer (c), n);
        }
        else if (auto* dst = outputPtr (out, numOut, outputMap, o.channel, offset))
        {
            juce::FloatVectorOperations::addWithMultiply (dst, soloBus.getReadPointer (0), 0.5f, n);
            juce::FloatVectorOperations::addWithMultiply (dst, soloBus.getReadPointer (1), 0.5f, n);
        }
    }
    if (soloPc && soloBus.getNumSamples() >= n)   // fone do computador (zeros quando ninguém está em solo)
        soloMonitor.push (soloBus.getReadPointer (0), soloBus.getReadPointer (1), n);
}

//==============================================================================
void RackEngine::configureLayout (juce::AudioPluginInstance& p, PluginSlot& slot, int w) const
{
    auto tryMain = [&p] (int channels) -> bool
    {
        auto layout = p.getBusesLayout();
        const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        if (layout.outputBuses.isEmpty())
            return false;
        for (int b = 0; b < layout.inputBuses.size(); ++b)
            layout.inputBuses.getReference (b) = b == 0 ? set : juce::AudioChannelSet::disabled();
        for (int b = 0; b < layout.outputBuses.size(); ++b)
            layout.outputBuses.getReference (b) = b == 0 ? set : juce::AudioChannelSet::disabled();
        if (p.checkBusesLayoutSupported (layout) && p.setBusesLayout (layout))
            return true;
        // alguns plugins não aceitam desativar o sidechain: tenta só o principal
        layout = p.getBusesLayout();
        if (! layout.inputBuses.isEmpty()) layout.inputBuses.getReference (0) = set;
        layout.outputBuses.getReference (0) = set;
        return p.checkBusesLayoutSupported (layout) && p.setBusesLayout (layout);
    };

    if (! tryMain (w))
        tryMain (w == 1 ? 2 : 1);

    slot.ioChannels = juce::jlimit (1, 2, p.getMainBusNumOutputChannels());
    slot.numChannels = juce::jlimit (1, maxFxChannels,
                                     juce::jmax (w, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()));
    if (w == 1 && slot.ioChannels >= 2)
        slot.numChannels = juce::jmax (2, slot.numChannels);
}

juce::String RackEngine::loadPlugin (int rack, int slotIndex, const juce::PluginDescription& desc, const juce::MemoryBlock* state)
{
    juce::String error;
    juce::Logger::writeToLog ("Plugin " + desc.name + ": criando...");
    auto instance = pluginFormats.createPluginInstance (desc, sampleRate.load(), maxChunk, error);
    if (instance == nullptr)
    {
        juce::Logger::writeToLog ("Falha ao carregar " + desc.name + ": " + error);
        return error.isNotEmpty() ? error : juce::String ("Não foi possível carregar o plugin."_t);
    }

    const bool au = desc.pluginFormatName == "AudioUnit";
    juce::MemoryBlock mergedState;   // AU: estado da cena montado sobre o padrão do plugin
    if (state != nullptr && state->getSize() > 0)
    {
        juce::Logger::writeToLog ("Plugin " + desc.name + ": restaurando estado");
        if (au)
        {
            juce::MemoryBlock def;
            instance->getStateInformation (def);
            juce::Logger::writeToLog ("  AU estado padrão: "_t + juce::String (mavAuStateSummary (def.getData(), def.getSize())));
            juce::Logger::writeToLog ("  AU estado da cena: " + juce::String (mavAuStateSummary (state->getData(), state->getSize())));

            // usa o plist do próprio plugin como base e troca só o bloco da Waves (formato nativo do AU)
            std::vector<unsigned char> m;
            std::string info;
            const bool ok = mavAuMergeState (def.getData(), def.getSize(), state->getData(), state->getSize(), m, info);
            juce::Logger::writeToLog ("  AU estado mesclado: " + juce::String (info) + (ok ? juce::String() : juce::String (" (usando o da cena)")));
            if (ok)
            {
                mergedState = juce::MemoryBlock (m.data(), m.size());
                state = &mergedState;
                juce::Logger::writeToLog ("  AU estado a aplicar: " + juce::String (mavAuStateSummary (state->getData(), state->getSize())));
            }
        }
        instance->setStateInformation (state->getData(), (int) state->getSize());
    }

    // AU: aplica o estado de novo depois do layout/prepare (mudar o formato do AU pode zerar os ajustes)
    insertPlugin (rack, slotIndex, std::move (instance), desc, au ? state : nullptr);
    return {};
}

void RackEngine::insertPlugin (int rackIndex, int slotIndex, std::unique_ptr<juce::AudioPluginInstance> instance,
                               const juce::PluginDescription& desc, const juce::MemoryBlock* state)
{
    if (! juce::isPositiveAndBelow (rackIndex, maxRacks) || ! juce::isPositiveAndBelow (slotIndex, slotsPerRack)
        || instance == nullptr)
        return;

    auto& r = racks[rackIndex];
    auto slot = std::make_unique<PluginSlot>();
    slot->description = desc;
    juce::Logger::writeToLog ("Plugin " + desc.name + ": layout (rack com " + juce::String (r.numChannels()) + " canais)");
    configureLayout (*instance, *slot, r.numChannels());
    juce::Logger::writeToLog ("Plugin " + desc.name + ": entradas " + juce::String (instance->getTotalNumInputChannels())
                              + ", saídas "_t + juce::String (instance->getTotalNumOutputChannels()) + ", buffer " + juce::String (slot->numChannels));
    instance->setPlayHead (&playHead);
    slot->instance = std::move (instance);
    slot->instance->addListener (&slot->listener);

    if (isDeviceRunning())
        preparePlugin (*slot);
    if (state != nullptr && state->getSize() > 0)
    {
        slot->instance->setStateInformation (state->getData(), (int) state->getSize());
        juce::MemoryBlock now;
        slot->instance->getStateInformation (now);
        juce::Logger::writeToLog ("  AU estado depois de aplicar: " + juce::String (mavAuStateSummary (now.getData(), now.getSize())));
    }
    slot->latency = slot->instance->getLatencySamples();
    juce::Logger::writeToLog ("Plugin " + desc.name + ": pronto, entrando no áudio"_t);

    auto* raw = slot.get();
    if (r.owned[slotIndex] != nullptr && onSlotWillChange) onSlotWillChange (rackIndex, slotIndex);
    auto old = std::move (r.owned[slotIndex]);
    r.owned[slotIndex] = std::move (slot);
    r.slots[slotIndex].store (raw, std::memory_order_release);
    r.used = true;
    retire (std::move (old));
    updateDelays();
}

void RackEngine::removePlugin (int rackIndex, int slotIndex)
{
    if (! juce::isPositiveAndBelow (rackIndex, maxRacks) || ! juce::isPositiveAndBelow (slotIndex, slotsPerRack))
        return;
    auto& r = racks[rackIndex];
    if (r.owned[slotIndex] == nullptr)
        return;
    if (onSlotWillChange) onSlotWillChange (rackIndex, slotIndex);
    r.slots[slotIndex].store (nullptr, std::memory_order_release);
    retire (std::move (r.owned[slotIndex]));
    updateDelays();
}

void RackEngine::movePlugin (int rackIndex, int from, int to)
{
    if (! juce::isPositiveAndBelow (rackIndex, maxRacks) || ! juce::isPositiveAndBelow (from, slotsPerRack)
        || ! juce::isPositiveAndBelow (to, slotsPerRack) || from == to)
        return;
    auto& r = racks[rackIndex];
    if (onSlotWillChange) { onSlotWillChange (rackIndex, from); onSlotWillChange (rackIndex, to); }
    std::swap (r.owned[from], r.owned[to]);
    r.slots[from].store (r.owned[from].get(), std::memory_order_release);
    r.slots[to].store (r.owned[to].get(), std::memory_order_release);
}

PluginSlot* RackEngine::getSlot (int rackIndex, int slotIndex) const
{
    if (! juce::isPositiveAndBelow (rackIndex, maxRacks) || ! juce::isPositiveAndBelow (slotIndex, slotsPerRack))
        return nullptr;
    return racks[rackIndex].owned[slotIndex].get();
}

void RackEngine::refreshRackChannels (int rackIndex)
{
    auto& r = getRack (rackIndex);
    const int w = r.numChannels();
    bool any = false;
    for (int s = 0; s < slotsPerRack; ++s)
        if (r.owned[s] != nullptr) { r.slots[s].store (nullptr, std::memory_order_release); any = true; }
    if (! any)
        return;

    waitForAudioThread();
    for (int s = 0; s < slotsPerRack; ++s)
        if (auto* slot = r.owned[s].get())
        {
            slot->instance->releaseResources();
            configureLayout (*slot->instance, *slot, w);
            if (isDeviceRunning())
                preparePlugin (*slot);
            r.slots[s].store (slot, std::memory_order_release);
        }
}

int RackEngine::getRackLatency (int rackIndex) const
{
    int total = 0;
    for (auto& s : racks[juce::jlimit (0, maxRacks - 1, rackIndex)].owned)
        if (s != nullptr && ! s->bypassed.load())
            total += s->latency.load();
    return total;
}

//==============================================================================
int RackEngine::groupDelaySamples (int group) const
{
    if (! juce::isPositiveAndBelow (group - 1, numLatencyGroups))
        return 0;
    const auto& g = latencyGroups[group - 1];
    const double sr = sampleRate.load();
    switch (g.units)
    {
        case 1:  return juce::roundToInt (g.amount * sr / 1000.0);
        case 2:  return juce::roundToInt (g.amount / (double) juce::jmax (1.0f, speedOfSound) * sr); // metros -> velocidade do som
        default: return juce::roundToInt (g.amount);
    }
}

void RackEngine::updateDelays()
{
    if (alignAllRacks)
    {
        // todos os racks em uso alinhados pela maior latência (+ atraso extra do grupo, se tiver)
        int mx = 0;
        for (int i = 0; i < maxRacks; ++i)
            if (racks[i].used.load()) mx = juce::jmax (mx, getRackLatency (i));
        for (int i = 0; i < maxRacks; ++i)
        {
            auto& r = racks[i];
            const int g = juce::jlimit (0, numLatencyGroups, r.latencyGroup);
            int d = r.used.load() ? mx - getRackLatency (i) : 0;
            if (g > 0 && latencyGroups[g - 1].on) d += groupDelaySamples (g);
            r.delaySamples = juce::jlimit (0, maxDelaySamples - 1, d);
        }
        return;
    }
    int maxLat[numLatencyGroups + 1] {};
    for (int i = 0; i < maxRacks; ++i)
        if (racks[i].used.load())
        {
            const int g = juce::jlimit (0, numLatencyGroups, racks[i].latencyGroup);
            if (g > 0 && latencyGroups[g - 1].on && latencyGroups[g - 1].autoAlign)
                maxLat[g] = juce::jmax (maxLat[g], getRackLatency (i));
        }

    for (int i = 0; i < maxRacks; ++i)
    {
        auto& r = racks[i];
        const int g = juce::jlimit (0, numLatencyGroups, r.latencyGroup);
        int d = 0;
        if (g > 0 && latencyGroups[g - 1].on)
            d = (latencyGroups[g - 1].autoAlign ? maxLat[g] - getRackLatency (i) : 0) + groupDelaySamples (g);
        r.delaySamples = juce::jlimit (0, maxDelaySamples - 1, d);
    }
}

//==============================================================================
void RackEngine::retire (std::unique_ptr<PluginSlot> slot)
{
    if (slot != nullptr)
        graveyard.push_back ({ std::move (slot), callbackCounter.load (std::memory_order_acquire) });
}

void RackEngine::waitForAudioThread()
{
    const auto target = callbackCounter.load (std::memory_order_acquire) + 2;
    const auto t0 = juce::Time::getMillisecondCounter();
    while (isDeviceRunning() && callbackCounter.load (std::memory_order_acquire) < target
           && juce::Time::getMillisecondCounter() - t0 < 500)
        juce::Thread::sleep (1);
}

void RackEngine::setMidiInputsEnabled (const juce::StringArray& ids)
{
    enabledMidiInputs = ids;
    for (auto& dev : juce::MidiInput::getAvailableDevices())
        deviceManager.setMidiInputDeviceEnabled (dev.identifier, ids.contains (dev.identifier) || ids.contains ("*"));
}

void RackEngine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.getRawDataSize() > 3 || m.isActiveSense() || m.isMidiClock())
        return;
    midiActivity = true;
    const auto* d = m.getRawData();
    juce::uint32 packed = 0;
    for (int i = 0; i < m.getRawDataSize(); ++i)
        packed |= (juce::uint32) d[i] << (8 * i);
    packed |= (juce::uint32) m.getRawDataSize() << 24;

    static juce::SpinLock writeLock; // vários dispositivos MIDI podem chamar de threads diferentes
    const juce::SpinLock::ScopedLockType sl (writeLock);
    const auto scope = midiFifo.write (1);
    if (scope.blockSize1 > 0) midiData[scope.startIndex1] = packed;
}

void RackEngine::timerCallback()
{
    // Plugins retirados só morrem depois de 2 callbacks completos
    const auto now = callbackCounter.load (std::memory_order_acquire);
    const bool idle = ! isDeviceRunning();
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [&] (const Retired& r) { return idle || now >= r.stamp + 2; }),
                     graveyard.end());

    // MIDI recebido -> thread de mensagens
    while (midiFifo.getNumReady() > 0)
    {
        juce::uint32 packed = 0;
        {
            const auto scope = midiFifo.read (1);
            if (scope.blockSize1 > 0) packed = midiData[scope.startIndex1];
        }
        const int size = (int) (packed >> 24);
        const juce::uint8 bytes[3] = { (juce::uint8) packed, (juce::uint8) (packed >> 8), (juce::uint8) (packed >> 16) };
        if (size > 0 && onMidi)
            onMidi (juce::MidiMessage (bytes, size));
    }

    // CLIP HOLD: apaga o clip depois do tempo escolhido
    if (clipHoldMs > 0)
    {
        const auto now = juce::Time::getMillisecondCounter();
        auto hold = [&] (std::atomic<bool>& f, juce::uint32& seen)
        {
            if (! f.load (std::memory_order_relaxed)) { seen = 0; return; }
            if (seen == 0) seen = now;
            else if (now - seen >= (juce::uint32) clipHoldMs) { f.store (false, std::memory_order_relaxed); seen = 0; }
        };
        for (int i = 0; i < maxRacks; ++i)
        {
            hold (racks[i].clipIn, clipSeenIn[i]);
            hold (racks[i].clipOut, clipSeenOut[i]);
        }
    }

    // Plugins que mudaram a latência (ex.: lookahead ligado) -> recalcula atrasos
    if (++lastLatencyCheck >= 12)
    {
        lastLatencyCheck = 0;
        bool changed = false;
        for (auto& r : racks)
            for (auto& s : r.owned)
                if (s != nullptr && s->instance != nullptr)
                {
                    const int l = s->instance->getLatencySamples();
                    if (l != s->latency.load()) { s->latency = l; changed = true; }
                }
        if (changed)
            updateDelays();
    }
}

} // namespace mav
