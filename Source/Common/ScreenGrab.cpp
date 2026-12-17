// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Captura da tela no Windows (miniaturas dos plugins e espelho do plugin no controle remoto). Sem acentos neste arquivo.
#include "ScreenGrab.h"
#include <cstdlib>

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

#ifndef PW_CLIENTONLY
 #define PW_CLIENTONLY 0x1
#endif
#ifndef PW_RENDERFULLCONTENT
 #define PW_RENDERFULLCONTENT 0x2
#endif

bool mavGrabWindowARGB (void* hwnd, int x, int y, int w, int h, std::vector<uint32_t>& out, int& outW, int& outH)
{
    HWND wnd = (HWND) hwnd;
    if (wnd == nullptr || w <= 0 || h <= 0 || IsIconic (wnd)) return false;
    RECT cr {};
    GetClientRect (wnd, &cr);
    const int cw = (int) cr.right, ch = (int) cr.bottom;
    if (cw <= 0 || ch <= 0) return false;
    POINT o { 0, 0 };
    ClientToScreen (wnd, &o);
    // recorte dentro da area cliente
    int rx = x - (int) o.x, ry = y - (int) o.y;
    if (rx < 0) { w += rx; rx = 0; }
    if (ry < 0) { h += ry; ry = 0; }
    if (rx + w > cw) w = cw - rx;
    if (ry + h > ch) h = ch - ry;
    if (w <= 0 || h <= 0) return false;

    HDC wdc = GetDC (wnd);
    if (wdc == nullptr) return false;
    HDC mem = CreateCompatibleDC (wdc);
    HBITMAP bmp = CreateCompatibleBitmap (wdc, cw, ch);
    HGDIOBJ old = SelectObject (mem, bmp);
    bool ok = PrintWindow (wnd, mem, PW_CLIENTONLY | PW_RENDERFULLCONTENT) != 0;
    if (! ok) ok = BitBlt (mem, 0, 0, cw, ch, wdc, 0, 0, SRCCOPY) != 0;
    SelectObject (mem, old);

    std::vector<uint32_t> all;
    if (ok)
    {
        BITMAPINFO bi {};
        bi.bmiHeader.biSize = sizeof (bi.bmiHeader);
        bi.bmiHeader.biWidth = cw;
        bi.bmiHeader.biHeight = -ch;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        all.assign ((size_t) cw * (size_t) ch, 0);
        ok = GetDIBits (mem, bmp, 0, (UINT) ch, all.data(), &bi, DIB_RGB_COLORS) == ch;
    }
    DeleteObject (bmp);
    DeleteDC (mem);
    ReleaseDC (wnd, wdc);
    if (! ok) return false;

    outW = w;
    outH = h;
    out.assign ((size_t) w * (size_t) h, 0);
    for (int iy = 0; iy < h; ++iy)
    {
        const uint32_t* src = all.data() + (size_t) (ry + iy) * (size_t) cw + (size_t) rx;
        uint32_t* dst = out.data() + (size_t) iy * (size_t) w;
        for (int ix = 0; ix < w; ++ix) dst[ix] = src[ix] | 0xff000000u;
    }
    return true;
}

namespace
{
    HWND mouseTarget = nullptr;      // janela que recebeu o clique (recebe o arraste ate soltar)
    bool mouseDown = false;
    POINT lastFinger { 0, 0 };
    DWORD lastDownTime = 0;
    POINT lastDownPt { 0, 0 };

    HWND deepestChildAt (HWND top, POINT screen)
    {
        HWND cur = top;
        for (int depth = 0; depth < 16; ++depth)
        {
            POINT cp = screen;
            ScreenToClient (cur, &cp);
            HWND c = ChildWindowFromPointEx (cur, cp, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
            if (c == nullptr || c == cur) break;
            cur = c;
        }
        return cur;
    }

    LPARAM clientParam (HWND wnd, POINT screen)
    {
        POINT cp = screen;
        ScreenToClient (wnd, &cp);
        return MAKELPARAM ((WORD) (short) cp.x, (WORD) (short) cp.y);
    }
}

void mavWindowToBack (void* hwnd)
{
    if (hwnd != nullptr)
        SetWindowPos ((HWND) hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void mavMouseWindow (void* hwnd, int kind, int x, int y, int wheel)
{
    HWND top = (HWND) hwnd;
    if (top == nullptr || ! IsWindow (top)) return;
    POINT finger { x, y };

    if (kind == 3)
    {
        HWND t = deepestChildAt (top, finger);
        PostMessage (t, WM_MOUSEWHEEL, MAKEWPARAM (0, (WORD) (short) (wheel * WHEEL_DELTA)), MAKELPARAM ((WORD) (short) x, (WORD) (short) y));
        return;
    }

    if (kind == 0)
    {
        mouseTarget = deepestChildAt (top, finger);
        mouseDown = true;
        lastFinger = finger;
        SetCursorPos (x, y);
        const DWORD now = GetTickCount();
        const bool dbl = now - lastDownTime < GetDoubleClickTime()
                         && std::abs (lastDownPt.x - x) < 12 && std::abs (lastDownPt.y - y) < 12
                         && (GetClassLongPtr (mouseTarget, GCL_STYLE) & CS_DBLCLKS) != 0;
        lastDownTime = dbl ? 0 : now;
        lastDownPt = finger;
        const LPARAM lp = clientParam (mouseTarget, finger);
        PostMessage (mouseTarget, WM_MOUSEMOVE, 0, lp);
        PostMessage (mouseTarget, dbl ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN, MK_LBUTTON, lp);
        return;
    }

    if (! mouseDown || mouseTarget == nullptr || ! IsWindow (mouseTarget)) { mouseDown = false; return; }

    // O cursor anda o mesmo tanto que o dedo, a partir de onde ele esta agora: plugins que escondem e
    // recentralizam o mouse no arraste (knob "infinito") continuam funcionando.
    POINT cur {};
    GetCursorPos (&cur);
    POINT p { cur.x + (finger.x - lastFinger.x), cur.y + (finger.y - lastFinger.y) };
    lastFinger = finger;
    if (kind == 1)
    {
        SetCursorPos (p.x, p.y);
        PostMessage (mouseTarget, WM_MOUSEMOVE, MK_LBUTTON, clientParam (mouseTarget, p));
    }
    else
    {
        PostMessage (mouseTarget, WM_LBUTTONUP, 0, clientParam (mouseTarget, p));
        mouseDown = false;
        mouseTarget = nullptr;
    }
}
#else
bool mavGrabScreenARGB (int, int, int, int, std::vector<uint32_t>&) { return false; }
bool mavGrabWindowARGB (void*, int, int, int, int, std::vector<uint32_t>&, int&, int&) { return false; }
void mavMouseWindow (void*, int, int, int, int) {}
void mavWindowToBack (void*) {}
#endif

#ifndef __APPLE__
bool mavGrabViewARGB (void*, int, int, int, int, std::vector<uint32_t>&, int&, int&) { return false; }
void mavMouseView (void*, int, float, float, int) {}
#endif
