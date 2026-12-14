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
