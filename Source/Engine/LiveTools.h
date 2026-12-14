// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <complex>
#include <vector>

namespace mav
{

/** Ferramentas de show da Overview: DUCKER, SOLO e ANTI-MIC (anti-microfonia).
    Aqui ficam só as contas (sem estado de thread), para o motor e o autoteste usarem. */
namespace LiveTools
{
    enum DuckRole { DuckNone = 0, DuckVoice = 1, DuckDucked = 2 };
    enum AfbMode  { AfbOff = 0, AfbLive = 1, AfbFixed = 2 };
    constexpr int maxNotches = 8;
    constexpr float notchQ = 20.0f;   // ~1/14 de oitava: estreito, quase não muda o timbre

    /** Coeficientes de um peaking EQ (RBJ), já normalizados: b0 b1 b2 a1 a2. */
    inline void peakingCoeffs (double sr, float freq, float gainDb, float q, float* c) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, sr * 0.49, (double) freq) / sr;
        const double alpha = std::sin (w0) / (2.0 * q);
        const double cw = std::cos (w0);
        const double a0 = 1.0 + alpha / A;
        c[0] = (float) ((1.0 + alpha * A) / a0);
        c[1] = (float) ((-2.0 * cw) / a0);
        c[2] = (float) ((1.0 - alpha * A) / a0);
        c[3] = (float) ((-2.0 * cw) / a0);
        c[4] = (float) ((1.0 - alpha / A) / a0);
    }

    /** Ganho (dB) do filtro numa frequência (para o autoteste e a tela). */
    inline float responseDb (const float* c, double sr, float freq) noexcept
    {
        const double w = juce::MathConstants<double>::twoPi * freq / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto num = (double) c[0] + (double) c[1] * z1 + (double) c[2] * z2;
        const auto den = 1.0 + (double) c[3] * z1 + (double) c[4] * z2;
        return (float) (20.0 * std::log10 (std::abs (num / den) + 1.0e-12));
    }

    struct Sensitivity { float pnpr, harmonicGap, minLevelDb; int frames; };
    inline Sensitivity sensitivity (int s) noexcept
    {
        // 0 baixa (só microfonia clara), 1 média, 2 alta (pega mais cedo, mais risco de cortar música)
        static const Sensitivity t[] = { { 20.0f, 18.0f, -36.0f, 8 }, { 15.0f, 14.0f, -42.0f, 6 }, { 11.0f, 11.0f, -48.0f, 4 } };
        return t[juce::jlimit (0, 2, s)];
    }

    /** Procura UM pico com cara de microfonia num espectro (magnitudes em dBFS, n/2 bins).
        Microfonia = tom puro: muito acima da vizinhança e sem harmônicos/sub-harmônico fortes.
        Devolve o bin (com fração, por interpolação) ou -1. */
    inline float findFeedbackPeak (const float* magDb, int numBins, double sr, int fftSize, int sens) noexcept
    {
        const auto S = sensitivity (sens);
        const int lo = juce::jmax (4, (int) (100.0 * fftSize / sr));
        const int hi = juce::jmin (numBins - 4, (int) (12000.0 * fftSize / sr));
        if (hi <= lo) return -1.0f;

        // 2 maiores picos locais
        int best[2] = { -1, -1 };
        for (int k = lo; k <= hi; ++k)
        {
            if (! (magDb[k] > magDb[k - 1] && magDb[k] >= magDb[k + 1])) continue;
            if (best[0] < 0 || magDb[k] > magDb[best[0]]) { best[1] = best[0]; best[0] = k; }
            else if (best[1] < 0 || magDb[k] > magDb[best[1]]) best[1] = k;
        }

        auto bandMax = [&] (float centre) -> float
        {
            const int c = juce::roundToInt (centre);
            float m = -200.0f;
            for (int j = juce::jmax (1, c - 2); j <= juce::jmin (numBins - 1, c + 2); ++j) m = juce::jmax (m, magDb[j]);
            return m;
        };

        for (int b : best)
        {
            if (b < 0) continue;
            const float p = magDb[b];
            if (p < S.minLevelDb) continue;

            // vizinhança de 1/3 de oitava para cada lado (sem o próprio pico)
            const int n0 = juce::jmax (1, (int) (b / 1.26f)), n1 = juce::jmin (numBins - 1, (int) (b * 1.26f) + 1);
            double sum = 0.0; int cnt = 0;
            for (int j = n0; j <= n1; ++j)
                if (std::abs (j - b) > 3) { sum += std::pow (10.0, magDb[j] / 10.0); ++cnt; }
            if (cnt == 0) continue;
            const float neigh = (float) (10.0 * std::log10 (sum / cnt + 1.0e-20));
            if (p - neigh < S.pnpr) continue;

            // voz/instrumento têm harmônicos (2f, 3f) ou o pico é harmônico de uma nota (f/2)
            bool harmonic = false;
            for (float h : { 2.0f, 3.0f })
                if (b * h < numBins - 3 && bandMax (b * h) > p - S.harmonicGap) harmonic = true;
            if (b / 2.0f > lo && bandMax (b / 2.0f) > p - S.harmonicGap) harmonic = true;
            if (harmonic) continue;

            // interpolação parabólica (frequência mais precisa)
            const float a = magDb[b - 1], c = magDb[b + 1];
            const float den = a - 2.0f * p + c;
            const float delta = std::abs (den) > 1.0e-6f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / den) : 0.0f;
            return (float) b + delta;
        }
        return -1.0f;
    }
}

} // namespace mav
