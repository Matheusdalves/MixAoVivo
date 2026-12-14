// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Captura de uma NSView no Mac (miniaturas dos plugins). Sem acentos neste arquivo.
// Nao usa captura de tela: desenha a propria janela do app, entao nao pede permissao de gravacao de tela.
#import <Cocoa/Cocoa.h>
#include "ScreenGrab.h"

bool mavGrabViewARGB (void* nsView, int x, int y, int w, int h, std::vector<uint32_t>& out, int& outW, int& outH)
{
    @autoreleasepool
    {
        NSView* v = (__bridge NSView*) nsView;
        if (v == nil || w <= 0 || h <= 0) return false;
        const CGFloat top = v.isFlipped ? (CGFloat) y : v.bounds.size.height - (CGFloat) y - (CGFloat) h;
        const NSRect r = NSMakeRect ((CGFloat) x, top, (CGFloat) w, (CGFloat) h);
        NSBitmapImageRep* rep = [v bitmapImageRepForCachingDisplayInRect: r];
        if (rep == nil) return false;
        [v cacheDisplayInRect: r toBitmapImageRep: rep];
        CGImageRef img = rep.CGImage;
        if (img == nullptr) return false;

        outW = (int) CGImageGetWidth (img);
        outH = (int) CGImageGetHeight (img);
        if (outW <= 0 || outH <= 0) return false;
        out.assign ((size_t) outW * (size_t) outH, 0);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate (out.data(), (size_t) outW, (size_t) outH, 8, (size_t) outW * 4, cs,
                                                  (CGBitmapInfo) kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CGColorSpaceRelease (cs);
        if (ctx == nullptr) return false;
        CGContextDrawImage (ctx, CGRectMake (0, 0, outW, outH), img);
        CGContextRelease (ctx);
        return true;
    }
}
