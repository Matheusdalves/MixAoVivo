// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
// Captura de imagem para as miniaturas dos plugins (sem JUCE).
// ATENCAO: sem acentos nos textos destes arquivos (ScreenGrab.cpp / .mm), senao o fix_utf8 quebra o build.
#include <cstdint>
#include <vector>

// Windows: copia um retangulo da tela (pixels fisicos). Saida ARGB, linha a linha.
bool mavGrabScreenARGB (int x, int y, int w, int h, std::vector<uint32_t>& out);

// Mac: desenha um pedaco da NSView (coordenadas em pontos, origem no topo). Saida ARGB e o tamanho em pixels.
bool mavGrabViewARGB (void* nsView, int x, int y, int w, int h, std::vector<uint32_t>& out, int& outW, int& outH);

// Espelho do plugin no controle remoto (celular / iPad).
// Windows: desenha a janela (PrintWindow, funciona mesmo coberta) e recorta o retangulo da tela (pixels fisicos).
bool mavGrabWindowARGB (void* hwnd, int x, int y, int w, int h, std::vector<uint32_t>& out, int& outW, int& outH);
// Mouse vindo do aparelho. kind: 0 apertou, 1 arrastou, 2 soltou, 3 rodinha (wheel = passos, + para cima).
// Windows: x, y em pixels fisicos da tela; vai para a janela filha que estiver no ponto (o plugin).
void mavMouseWindow (void* hwnd, int kind, int x, int y, int wheel);
// Mac: x, y em pontos dentro da NSView (origem no topo). Eventos entregues so a janela do app (sem pedir permissao).
void mavMouseView (void* nsView, int kind, float x, float y, int wheel);
// Windows: manda a janela para tras de todas, sem ativar (janela do plugin aberta pelo controle remoto).
void mavWindowToBack (void* hwnd);
