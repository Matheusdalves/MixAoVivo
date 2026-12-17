// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
// Espelho do plugin no controle remoto: a janela do plugin no PC vira uma imagem no aparelho, e o toque
// no aparelho vira mouse na janela. Tudo na thread de mensagens (nada no áudio). A imagem é só uma cópia
// dos pixels; a compressão em JPEG é feita na thread do servidor.
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Common/ScreenGrab.h"

namespace mav::PluginMirror
{

inline juce::Image fromARGB (const std::vector<uint32_t>& px, int w, int h)
{
    if (w <= 0 || h <= 0 || px.size() < (size_t) w * (size_t) h) return {};
    juce::Image img (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
    {
        auto* dst = reinterpret_cast<uint32_t*> (bd.getLinePointer (y));
        const uint32_t* src = px.data() + (size_t) y * (size_t) w;
        for (int x = 0; x < w; ++x) dst[x] = src[x] | 0xff000000u;   // opaco
    }
    return img;
}

/** Foto do editor do plugin (thread de mensagens). Imagem inválida se o sistema não deixou copiar. */
inline juce::Image grab (juce::Component& editor)
{
    if (! editor.isShowing() || editor.getWidth() < 20 || editor.getHeight() < 20) return {};
    auto* peer = editor.getPeer();
    if (peer == nullptr) return {};
    std::vector<uint32_t> px;
   #if JUCE_WINDOWS
    const auto r = juce::Desktop::getInstance().getDisplays().logicalToPhysical (editor.getScreenBounds());
    int w = 0, h = 0;
    if (! mavGrabWindowARGB (peer->getNativeHandle(), r.getX(), r.getY(), r.getWidth(), r.getHeight(), px, w, h)) return {};
    return fromARGB (px, w, h);
   #elif JUCE_MAC
    const auto r = peer->getComponent().getLocalArea (&editor, editor.getLocalBounds());
    int w = 0, h = 0;
    if (! mavGrabViewARGB (peer->getNativeHandle(), r.getX(), r.getY(), r.getWidth(), r.getHeight(), px, w, h)) return {};
    return fromARGB (px, w, h);
   #else
    juce::ignoreUnused (px);
    return {};
   #endif
}

/** Toque do aparelho (x, y de 0 a 1 sobre a imagem). kind: 0 apertou, 1 arrastou, 2 soltou, 3 rodinha. */
inline void mouse (juce::Component& editor, int kind, float nx, float ny, int wheel)
{
    auto* peer = editor.getPeer();
    if (peer == nullptr || ! editor.isShowing()) return;
    nx = juce::jlimit (0.0f, 1.0f, nx);
    ny = juce::jlimit (0.0f, 1.0f, ny);
    const auto local = juce::Point<float> (nx * (float) editor.getWidth(), ny * (float) editor.getHeight());
   #if JUCE_WINDOWS
    const auto screen = editor.localPointToGlobal (local).roundToInt();
    const auto phys = juce::Desktop::getInstance().getDisplays().logicalToPhysical (screen);
    mavMouseWindow (peer->getNativeHandle(), kind, phys.x, phys.y, wheel);
   #elif JUCE_MAC
    const auto p = peer->getComponent().getLocalPoint (&editor, local);
    mavMouseView (peer->getNativeHandle(), kind, p.x, p.y, wheel);
   #else
    juce::ignoreUnused (kind, local, wheel);
   #endif
}

/** Uma assinatura rápida dos pixels: se não mudou, o aparelho não precisa baixar de novo. */
inline juce::String signature (const juce::Image& img)
{
    if (! img.isValid()) return {};
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    juce::uint64 h = 1469598103934665603ull;
    for (int y = 0; y < img.getHeight(); y += 2)
    {
        const auto* line = bd.getLinePointer (y);
        for (int x = 0; x < bd.width * bd.pixelStride; x += 4)
            h = (h ^ (juce::uint64) (line[x] | (line[x + 1] << 8) | (line[x + 2] << 16))) * 1099511628211ull;
    }
    return juce::String::toHexString ((juce::int64) h) + "-" + juce::String (img.getWidth()) + "x" + juce::String (img.getHeight());
}

/** JPEG para mandar ao aparelho (pode rodar fora da thread de mensagens). No máximo 1600 px de largura. */
inline juce::MemoryBlock toJpeg (juce::Image img)
{
    if (img.getWidth() > 1600)
        img = img.rescaled (1600, juce::jmax (1, img.getHeight() * 1600 / img.getWidth()), juce::Graphics::mediumResamplingQuality);
    juce::MemoryOutputStream out;
    juce::JPEGImageFormat jpg;
    jpg.setQuality (0.72f);
    jpg.writeImageToStream (img, out);
    return out.getMemoryBlock();
}

} // namespace mav::PluginMirror
