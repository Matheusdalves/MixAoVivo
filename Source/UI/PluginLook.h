// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace mav
{

/** Visual novo dos plugins: cada tipo tem uma cor de contorno e um ícone (EQ, dinâmica, reverb, delay, timbre). */
namespace PluginLook
{
    enum class Kind { eq, dynamics, reverb, delay, tone, other };

    inline Kind kindOf (const juce::PluginDescription& d)
    {
        const auto n = (d.name + " " + d.descriptiveName + " " + d.category).toLowerCase();
        auto has = [&n] (std::initializer_list<const char*> words)
        {
            for (auto* w : words) if (n.contains (w)) return true;
            return false;
        };
        if (has ({ "verb", "room", "hall", "plate", "spring", "ambien", "space" }))                       return Kind::reverb;
        if (has ({ "delay", "echo", "doubler", "chorus", "flang", "phaser", "modul" }))                  return Kind::delay;
        if (has ({ "comp", "limit", "gate", "expan", "de-ess", "deess", "sibil", "dyn", "1176", "la-2",
                   "pro-c", "pro-l", "pro-g", "pro-ds", "maxim", "leveler", "vocal rider", "transient" }))  return Kind::dynamics;
        if (has ({ "shelf", "air", "exciter", "satur", "tape", "drive", "harmon", "tube", "warm" }))      return Kind::tone;
        if (has ({ "eq", "pro-q", "filter", "pultec", "q10", "q6", "parametric", "graphic" }))           return Kind::eq;
        return Kind::other;
    }

    inline juce::Colour colourOf (Kind k)
    {
        switch (k)
        {
            case Kind::eq:       return juce::Colour (0xfff5c542); // amarelo
            case Kind::dynamics: return juce::Colour (0xffff7a45); // laranja
            case Kind::reverb:   return juce::Colour (0xff8b6cff); // roxo
            case Kind::delay:    return juce::Colour (0xff5b8cff); // azul
            case Kind::tone:     return juce::Colour (0xffa3e635); // verde-limão
            case Kind::other:    break;
        }
        return juce::Colour (0xff2fd4bf);                          // verde-água
    }

    inline juce::Colour colourOf (const juce::PluginDescription& d) { return colourOf (kindOf (d)); }

    /** Desenha o ícone do tipo de plugin, em traço, dentro de r. */
    inline void drawIcon (juce::Graphics& g, juce::Rectangle<float> r, Kind k, juce::Colour c)
    {
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s);
        const float w = juce::jmax (1.4f, s * 0.085f);
        auto P = [&r] (float x, float y) { return juce::Point<float> (r.getX() + r.getWidth() * x, r.getY() + r.getHeight() * y); };
        juce::Path p;
        g.setColour (c);
        const juce::PathStrokeType st (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        switch (k)
        {
            case Kind::eq: // três faders
            {
                const float xs[] = { 0.22f, 0.5f, 0.78f }, ks[] = { 0.65f, 0.32f, 0.55f };
                for (int i = 0; i < 3; ++i)
                {
                    p.startNewSubPath (P (xs[i], 0.1f)); p.lineTo (P (xs[i], 0.9f));
                    const auto kc = P (xs[i], ks[i]);
                    g.fillEllipse (kc.x - s * 0.1f, kc.y - s * 0.1f, s * 0.2f, s * 0.2f);
                }
                g.strokePath (p, st);
                return;
            }
            case Kind::dynamics: // raio
                p.startNewSubPath (P (0.56f, 0.06f)); p.lineTo (P (0.22f, 0.56f)); p.lineTo (P (0.47f, 0.56f));
                p.lineTo (P (0.42f, 0.94f)); p.lineTo (P (0.78f, 0.44f)); p.lineTo (P (0.53f, 0.44f)); p.closeSubPath();
                g.strokePath (p, st);
                return;
            case Kind::reverb: // arcos
                p.addCentredArc (P (0.5f, 0.8f).x, P (0.5f, 0.8f).y, s * 0.4f, s * 0.4f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                p.addCentredArc (P (0.5f, 0.8f).x, P (0.5f, 0.8f).y, s * 0.22f, s * 0.22f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.strokePath (p, st);
                g.fillEllipse (P (0.5f, 0.8f).x - w, P (0.5f, 0.8f).y - w, w * 2.0f, w * 2.0f);
                return;
            case Kind::delay: // ecos
                for (int i = 0; i < 3; ++i)
                {
                    const float a = 1.0f - 0.3f * (float) i;
                    g.setColour (c.withMultipliedAlpha (a));
                    g.drawRoundedRectangle (juce::Rectangle<float> (P (0.12f + 0.24f * (float) i, 0.3f), P (0.36f + 0.24f * (float) i, 0.7f)), s * 0.06f, w);
                }
                return;
            case Kind::tone: // curva de shelf
                p.startNewSubPath (P (0.08f, 0.68f)); p.lineTo (P (0.34f, 0.68f));
                p.cubicTo (P (0.52f, 0.68f), P (0.48f, 0.3f), P (0.66f, 0.3f)); p.lineTo (P (0.92f, 0.3f));
                g.strokePath (p, st);
                g.setColour (c.withMultipliedAlpha (0.4f));
                g.drawLine ({ P (0.08f, 0.88f), P (0.92f, 0.88f) }, w);
                return;
            case Kind::other: // onda
                p.startNewSubPath (P (0.08f, 0.5f));
                p.cubicTo (P (0.25f, 0.1f), P (0.35f, 0.1f), P (0.5f, 0.5f));
                p.cubicTo (P (0.65f, 0.9f), P (0.75f, 0.9f), P (0.92f, 0.5f));
                g.strokePath (p, st);
                return;
        }
    }

    /** Caixinha do plugin: quadrado arredondado com contorno colorido e o ícone no meio. */
    inline void drawBox (juce::Graphics& g, juce::Rectangle<float> r, const juce::PluginDescription& d, bool active, bool selected)
    {
        const auto k = kindOf (d);
        auto c = colourOf (k);
        if (! active) c = c.withMultipliedSaturation (0.25f).withMultipliedAlpha (0.55f);
        const float rad = r.getWidth() * 0.24f;
        if (selected)
        {
            g.setColour (c.withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (5.0f), rad + 5.0f);
        }
        g.setColour (juce::Colour (0xff101013));
        g.fillRoundedRectangle (r, rad);
        g.setColour (c);
        g.drawRoundedRectangle (r.reduced (1.0f), rad, 2.0f);
        drawIcon (g, r.reduced (r.getWidth() * 0.28f), k, c);
    }
}

} // namespace mav
