// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "LiveTools.h"
#include <algorithm>
#include <cmath>

namespace mav
{

/** BANDA AUTO: segura a mix da banda igual à mix aprendida (APRENDER).
    Cada rack tem uma referência: volume percebido (loudness) e o desenho do timbre em 6 faixas.
    Com o AUTO ligado, o app compara o que está soando com a referência e corrige devagar
    o volume (+3 / -9 dB) e um EQ largo e leve (+-4 dB por faixa).
    A medição é feita ANTES da correção (sem laço de realimentação: não oscila).
    Aqui ficam só as contas, para o motor e o autoteste usarem. */
namespace BandAuto
{
    constexpr int numBands = 6;

    // faixas de medição (Hz): grave, médio-grave, médio, presença, brilho, ar
    inline constexpr float bandEdge[numBands + 1] = { 40.0f, 160.0f, 500.0f, 1600.0f, 4000.0f, 8000.0f, 16000.0f };
    // filtros de correção: 0 = shelf de grave, 5 = shelf de agudo, os outros são sinos largos
    inline constexpr float eqFreq[numBands] = { 120.0f, 280.0f, 900.0f, 2500.0f, 5600.0f, 9000.0f };
    constexpr float eqQ = 1.0f;                // ~1,4 oitava: largo, só "tempera" o timbre

    constexpr float maxUpDb = 3.0f;            // sobe pouco: evita microfonia
    constexpr float maxDownDb = -9.0f;
    constexpr float maxEqDb = 4.0f;
    constexpr float eqAmount = 0.6f;           // corrige 60% da diferença de timbre (suave)
    constexpr float gainSlewDbPerSec = 1.0f;
    constexpr float eqSlewDbPerSec = 0.5f;
    constexpr float offSlewDbPerSec = 20.0f;   // desligar/TRAVAR: volta a 0 dB em menos de meio segundo
    constexpr float gateDb = -50.0f;           // abaixo disso o rack está parado (não mede)
    constexpr float relGateDb = 20.0f;         // e nem quando cai muito abaixo do próprio nível (só vazamento)
    constexpr float smoothSeconds = 3.0f;      // média do nível medido
    constexpr float minLearnSeconds = 3.0f;    // tempo mínimo tocando para ter referência
    constexpr float learnSeconds = 30.0f;      // o APRENDER termina sozinho depois disso
    constexpr float toneFloorDb = -30.0f;      // faixa com pouca energia na referência: não mexe nela

    struct Profile
    {
        float levelDb = -200.0f;               // loudness (ponderação K aproximada), dB relativo
        float toneDb[numBands] {};             // energia de cada faixa menos levelDb
    };

    /** Peso K (BS.1770) em dB numa frequência: shelf de agudo + corte de grave. */
    inline float kWeightDb (float freq) noexcept
    {
        static const float shelf[5] = { 1.53512485958697f, -2.69169618940638f, 1.19839281085285f, -1.69065929318241f, 0.73248077421585f };
        static const float hpf[5]   = { 1.0f, -2.0f, 1.0f, -1.99004745483398f, 0.99007225036621f };
        const float f = juce::jlimit (10.0f, 22000.0f, freq);
        return LiveTools::responseDb (shelf, 48000.0, f) + LiveTools::responseDb (hpf, 48000.0, f);
    }

    /** Perfil a partir das potências por faixa e da potência ponderada (lineares). */
    inline Profile makeProfile (const double* bandPower, double weightedPower) noexcept
    {
        Profile p;
        p.levelDb = (float) (10.0 * std::log10 (weightedPower + 1.0e-20));
        for (int b = 0; b < numBands; ++b)
            p.toneDb[b] = (float) (10.0 * std::log10 (bandPower[b] + 1.0e-20)) - p.levelDb;
        return p;
    }

    /** Soma o espectro de potência (n/2 bins) nas faixas e na potência ponderada. weightLin: peso K linear por bin. */
    inline void accumulate (const float* power, const float* weightLin, int numBins, double sr, int fftSize,
                            double* bandPower, double& weightedPower) noexcept
    {
        for (int b = 0; b < numBands; ++b) bandPower[b] = 0.0;
        weightedPower = 0.0;
        const double binHz = sr / fftSize;
        int band = 0;
        for (int k = 1; k < numBins; ++k)
        {
            const float f = (float) (k * binHz);
            if (f < 20.0f) continue;
            if (f > 20000.0f) break;
            weightedPower += (double) power[k] * weightLin[k];
            while (band < numBands && f >= bandEdge[band + 1]) ++band;
            if (band < numBands && f >= bandEdge[0]) bandPower[band] += power[k];
        }
    }

    /** Mediana (ordena o próprio array). */
    inline float median (float* v, int n) noexcept
    {
        if (n <= 0) return 0.0f;
        std::sort (v, v + n);
        return (n & 1) ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
    }

    /** Correção de volume: quanto o rack se afastou da referência, descontando o quanto a banda
        inteira se afastou (mediana). Se todo mundo subiu junto, ninguém mexe. */
    inline float gainTarget (float deviationDb, float commonDb) noexcept
    {
        return juce::jlimit (maxDownDb, maxUpDb, -(deviationDb - commonDb));
    }

    /** Correção de uma faixa do EQ. refMaxTone = maior toneDb da referência (para ignorar faixas vazias). */
    inline float eqTarget (float measuredTone, float refTone, float refMaxTone) noexcept
    {
        if (refTone < refMaxTone + toneFloorDb || measuredTone < refMaxTone + toneFloorDb - 10.0f) return 0.0f;
        return juce::jlimit (-maxEqDb, maxEqDb, -eqAmount * (measuredTone - refTone));
    }

    inline float slew (float cur, float target, float maxStep) noexcept
    {
        return cur + juce::jlimit (-maxStep, maxStep, target - cur);
    }

    //==========================================================================
    /** Shelf (RBJ), normalizado: b0 b1 b2 a1 a2. */
    inline void shelfCoeffs (double sr, float freq, float gainDb, bool high, float* c) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, sr * 0.45, (double) freq) / sr;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / 2.0 * std::sqrt (2.0);   // S = 1
        const double sq = 2.0 * std::sqrt (A) * alpha;
        double b0, b1, b2, a0, a1, a2;
        if (! high)
        {
            b0 = A * ((A + 1) - (A - 1) * cw + sq);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - sq);
            a0 = (A + 1) + (A - 1) * cw + sq;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - sq;
        }
        else
        {
            b0 = A * ((A + 1) + (A - 1) * cw + sq);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - sq);
            a0 = (A + 1) - (A - 1) * cw + sq;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - sq;
        }
        c[0] = (float) (b0 / a0); c[1] = (float) (b1 / a0); c[2] = (float) (b2 / a0);
        c[3] = (float) (a1 / a0); c[4] = (float) (a2 / a0);
    }

    /** Coeficientes da faixa b do EQ de correção. */
    inline void eqCoeffs (int b, double sr, float gainDb, float* c) noexcept
    {
        if (b == 0)                 shelfCoeffs (sr, eqFreq[0], gainDb, false, c);
        else if (b == numBands - 1) shelfCoeffs (sr, eqFreq[b], gainDb, true, c);
        else                        LiveTools::peakingCoeffs (sr, eqFreq[b], gainDb, eqQ, c);
    }

    /** Referência guardada no show: "nivel:t0:t1:t2:t3:t4:t5". */
    inline juce::String profileToString (const Profile& p)
    {
        juce::String s (p.levelDb, 2);
        for (float t : p.toneDb) s << ":" << juce::String (t, 2);
        return s;
    }

    inline bool profileFromString (const juce::String& s, Profile& p)
    {
        juce::StringArray parts;
        parts.addTokens (s, ":", {});
        if (parts.size() != numBands + 1) return false;
        p.levelDb = parts[0].getFloatValue();
        for (int b = 0; b < numBands; ++b) p.toneDb[b] = parts[b + 1].getFloatValue();
        return true;
    }
}

} // namespace mav
