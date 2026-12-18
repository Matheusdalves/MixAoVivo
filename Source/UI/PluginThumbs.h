// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
// Miniaturas dos plugins nos slots da página RACK (igual ao SuperRack).
// A foto da tela do plugin é tirada uma vez, na primeira vez que ele aparece embutido, e fica em
// <dados do app>/MixAoVivo/Miniaturas/<hash>.png. Desenhar é só copiar uma imagem pequena: não pesa no áudio.
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Common/ScreenGrab.h"
#include <map>

namespace mav
{

class PluginThumbs
{
public:
    static PluginThumbs& get() { static PluginThumbs t; return t; }

    static juce::String keyFor (const juce::PluginDescription& d)
    {
        return juce::String::toHexString (d.createIdentifierString().hashCode64());
    }

    /** Miniatura salva (ou imagem inválida se ainda não existe). Lê do disco só na primeira vez. */
    juce::Image find (const juce::PluginDescription& d)
    {
        const auto k = keyFor (d);
        auto it = cache.find (k);
        if (it != cache.end()) return it->second;
        auto img = juce::ImageFileFormat::loadFrom (folder().getChildFile (k + ".png"));
        cache[k] = img;
        return img;
    }

    bool has (const juce::PluginDescription& d) { return find (d).isValid(); }

    /** Tira a foto do editor do plugin que está na tela. Devolve true se salvou.
        visible (opcional, em coordenadas de tela): só a parte do plugin que aparece, para plugins
        maiores que a área (com rolagem), como o Q10/Q3 da Waves. */
    bool capture (juce::Component& editor, const juce::PluginDescription& d, juce::Rectangle<int> visible = {})
    {
        auto img = grab (editor, visible);
        if (! img.isValid() || looksBlank (img)) return false;
        // reduz para no máximo 320x200: arquivo de poucos KB e desenho leve
        const float f = juce::jmin (1.0f, 320.0f / (float) img.getWidth(), 200.0f / (float) img.getHeight());
        if (f < 1.0f)
            img = img.rescaled (juce::jmax (1, juce::roundToInt (img.getWidth() * f)),
                                juce::jmax (1, juce::roundToInt (img.getHeight() * f)), juce::Graphics::highResamplingQuality);
        const auto k = keyFor (d);
        auto file = folder().getChildFile (k + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat png;
        if (! out.openedOk() || ! png.writeImageToStream (img, out)) return false;
        cache[k] = img;
        juce::Logger::writeToLog ("Miniatura salva: " + d.name + " (" + juce::String (img.getWidth()) + "x" + juce::String (img.getHeight()) + ")");
        return true;
    }

private:
    static juce::File folder()
    {
        auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
       #if JUCE_MAC
                     .getChildFile ("Application Support")
       #endif
                     .getChildFile ("MixAoVivo").getChildFile ("Miniaturas");
        f.createDirectory();
        return f;
    }

    static juce::Image fromARGB (const std::vector<uint32_t>& px, int w, int h)
    {
        if (w <= 0 || h <= 0 || px.size() < (size_t) w * (size_t) h) return {};
        juce::Image img (juce::Image::ARGB, w, h, false);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            std::memcpy (bd.getLinePointer (y), px.data() + (size_t) y * (size_t) w, (size_t) w * 4);
        return img;
    }

    static juce::Image grab (juce::Component& editor, juce::Rectangle<int> visible)
    {
        if (! editor.isShowing() || editor.getWidth() < 40 || editor.getHeight() < 30) return {};
        auto screen = editor.getScreenBounds();
        if (! visible.isEmpty()) screen = screen.getIntersection (visible);
        if (screen.getWidth() < 40 || screen.getHeight() < 30) return {};
        std::vector<uint32_t> px;
       #if JUCE_WINDOWS
        const auto r = juce::Desktop::getInstance().getDisplays().logicalToPhysical (screen);
        if (! mavGrabScreenARGB (r.getX(), r.getY(), r.getWidth(), r.getHeight(), px)) return {};
        return fromARGB (px, r.getWidth(), r.getHeight());
       #elif JUCE_MAC
        auto* peer = editor.getPeer();
        if (peer == nullptr) return {};
        const auto r = peer->getComponent().getLocalArea (nullptr, screen);
        int w = 0, h = 0;
        if (! mavGrabViewARGB (peer->getNativeHandle(), r.getX(), r.getY(), r.getWidth(), r.getHeight(), px, w, h)) return {};
        return fromARGB (px, w, h);
       #else
        juce::ignoreUnused (px);
        return {};
       #endif
    }

    /** Captura vazia (tudo de uma cor só): o plugin ainda não desenhou, ou o sistema não deixou copiar. */
    static bool looksBlank (const juce::Image& img)
    {
        const auto first = img.getPixelAt (img.getWidth() / 2, img.getHeight() / 2);
        int diff = 0;
        for (int iy = 1; iy < 12; ++iy)
            for (int ix = 1; ix < 12; ++ix)
            {
                const auto c = img.getPixelAt (img.getWidth() * ix / 12, img.getHeight() * iy / 12);
                diff = juce::jmax (diff, std::abs ((int) c.getRed() - first.getRed()), std::abs ((int) c.getGreen() - first.getGreen()),
                                   std::abs ((int) c.getBlue() - first.getBlue()));
            }
        return diff < 12;
    }

    std::map<juce::String, juce::Image> cache;
};

} // namespace mav
