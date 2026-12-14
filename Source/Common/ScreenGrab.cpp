// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Captura da tela no Windows (miniaturas dos plugins). Sem acentos neste arquivo.
#include "ScreenGrab.h"

#ifdef _WIN32
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>

bool mavGrabScreenARGB (int x, int y, int w, int h, std::vector<uint32_t>& out)
{
    if (w <= 0 || h <= 0) return false;
    HDC screen = GetDC (nullptr);
    if (screen == nullptr) return false;
    HDC mem = CreateCompatibleDC (screen);
    HBITMAP bmp = CreateCompatibleBitmap (screen, w, h);
    HGDIOBJ old = SelectObject (mem, bmp);
    bool ok = BitBlt (mem, 0, 0, w, h, screen, x, y, SRCCOPY) != 0;

    BITMAPINFO bi {};
    bi.bmiHeader.biSize = sizeof (bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   // de cima para baixo
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    out.assign ((size_t) w * (size_t) h, 0);
    SelectObject (mem, old);
    if (ok) ok = GetDIBits (mem, bmp, 0, (UINT) h, out.data(), &bi, DIB_RGB_COLORS) == h;
    for (auto& p : out) p |= 0xff000000u;   // BI_RGB vem com alfa 0

    DeleteObject (bmp);
    DeleteDC (mem);
    ReleaseDC (nullptr, screen);
    return ok;
}
#else
bool mavGrabScreenARGB (int, int, int, int, std::vector<uint32_t>&) { return false; }
#endif

#ifndef __APPLE__
bool mavGrabViewARGB (void*, int, int, int, int, std::vector<uint32_t>&, int&, int&) { return false; }
#endif
