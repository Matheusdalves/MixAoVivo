// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Captura de uma NSView no Mac (miniaturas dos plugins). Sem acentos neste arquivo.
// Nao usa captura de tela: desenha a propria janela do app, entao nao pede permissao de gravacao de tela.
#import <Cocoa/Cocoa.h>
#include "ScreenGrab.h"
#include <cmath>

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

// Mouse vindo do aparelho (espelho do plugin). Os eventos vao direto para a janela do app (sendEvent),
// sem mexer no cursor do Mac e sem pedir permissao de acessibilidade.
void mavMouseView (void* nsView, int kind, float x, float y, int wheel)
{
    @autoreleasepool
    {
        static NSTimeInterval lastDown = 0;
        static NSPoint lastDownPt = NSZeroPoint;
        static NSInteger clicks = 1;

        NSView* v = (__bridge NSView*) nsView;
        NSWindow* w = v != nil ? v.window : nil;
        if (w == nil) return;
        const CGFloat vy = v.isFlipped ? (CGFloat) y : v.bounds.size.height - (CGFloat) y;
        const NSPoint inWindow = [v convertPoint: NSMakePoint ((CGFloat) x, vy) toView: nil];
        const NSTimeInterval now = [NSProcessInfo processInfo].systemUptime;

        if (kind == 3)
        {
            CGEventRef ev = CGEventCreateScrollWheelEvent (nullptr, kCGScrollEventUnitLine, 1, (int32_t) wheel);
            if (ev == nullptr) return;
            const NSPoint sp = [w convertPointToScreen: inWindow];
            const CGFloat mainH = NSScreen.screens.count > 0 ? NSScreen.screens[0].frame.size.height : 0;
            CGEventSetLocation (ev, CGPointMake (sp.x, mainH - sp.y));
            NSEvent* ne = [NSEvent eventWithCGEvent: ev];
            CFRelease (ev);
            NSView* hit = [w.contentView hitTest: [w.contentView convertPoint: inWindow fromView: nil]];
            if (ne != nil && hit != nil) [hit scrollWheel: ne];
            return;
        }

        NSEventType type = NSEventTypeLeftMouseDragged;
        if (kind == 0)
        {
            const bool dbl = now - lastDown < [NSEvent doubleClickInterval]
                             && std::fabs (lastDownPt.x - inWindow.x) < 8 && std::fabs (lastDownPt.y - inWindow.y) < 8;
            clicks = dbl ? clicks + 1 : 1;
            lastDown = now;
            lastDownPt = inWindow;
            type = NSEventTypeLeftMouseDown;
        }
        else if (kind == 2)
            type = NSEventTypeLeftMouseUp;

        NSEvent* e = [NSEvent mouseEventWithType: type location: inWindow modifierFlags: 0 timestamp: now
                                    windowNumber: w.windowNumber context: nil eventNumber: 0
                                      clickCount: clicks pressure: kind == 2 ? 0.0f : 1.0f];
        if (e != nil) [w sendEvent: e];
    }
}
