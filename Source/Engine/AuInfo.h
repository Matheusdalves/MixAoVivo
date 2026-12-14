// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include <string>
#include <vector>

/** Mac: nome e fabricante de um Audio Unit (identificador do JUCE) sem abrir o plugin. Nos outros sistemas devolve false. */
bool mavAuNameAndVendor (const std::string& identifier, std::string& name, std::string& vendor);

/** Mac: resumo legível de um estado de Audio Unit (plist do ClassInfo): chaves, números e o começo dos dados em hex.
    Serve para diagnóstico no log. Nos outros sistemas devolve vazio. */
std::string mavAuStateSummary (const void* data, size_t size);

/** Mac: junta o estado da cena com o estado padrao do proprio Audio Unit.
    Parte do plist padrao do plugin (mantem todas as chaves dele) e troca so o bloco da Waves (o que tem "XPst"),
    copiando a moldura do padrao: o que vem antes e depois do bloco e a ordem dos bytes dos numeros.
    Se o padrao nao tiver o bloco da Waves, poe o "data" da cena no plist padrao.
    Devolve false se nao conseguir (nos outros sistemas, sempre). */
bool mavAuMergeState (const void* defaultState, size_t defaultSize, const void* sceneState, size_t sceneSize,
                      std::vector<unsigned char>& out, std::string& info);
