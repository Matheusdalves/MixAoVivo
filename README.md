# Mix Ao Vivo

> **Software proprietário. Todos os direitos reservados.** Proibido copiar, modificar ou distribuir sem
> autorização do autor. Veja [LICENSE](LICENSE).

Rack de plugins para show ao vivo (estilo "rack performer"): até **64 racks com 8 plugins cada**, snapshots,
automix, compensação de latência e endereçamento automático de mesas. Roda no **Windows** e no **macOS**.

## Páginas

| Página | O que tem |
|---|---|
| **Barra superior** | Snapshot atual (número + nome, EDITED/PREVIEW), `<` `>` para escolher, **RECALL**, **STORE**, **STORE NEW**, **UNDO**, abas, **BPM** (arraste) + **TAP**, CPU/latência/taxa/buffer, LED de MIDI, **LOCK** e **MENU** (novo/abrir/salvar show, histórico do autosave, plugins, tela cheia). |
| **OVERVIEW 1** | Racks em colunas: entrada A/B, ganho de entrada, 8 slots, ON, medidores IN/OUT, ganho de saída, MUTE, saída. Coluna da esquerda: **RACKS / AUTOMIX**, **AUTOMIX ENABLE**, camadas **1-16 … 49-64**, **ALL** (64 racks compactos) e **PAGE 1-4** personalizadas (clique direito para montar). |
| **OVERVIEW 2** | Os mesmos racks em linhas (os 8 plugins lado a lado). |
| **RACK** | Um rack em detalhe: IN A / IN B / A-B, OUT A / OUT B, ganhos, ON/MUTE, Latency Group, Link Group, automix, 8 slots com OPEN/BYPASS/UP/DOWN/REPLACE/REMOVE, presets de rack (.mavrack), copiar e limpar. |
| **SHOW** | Lista de snapshots (recall com duplo clique, store, insert, duplicate, delete, mover, renomear, MIDI PC, notas) e a grade **SCOPE** (por snapshot) / **RECALL SAFE** (global) por rack × item. |
| **PATCH** | Tabela dos 64 racks (IN A, IN B, A/B, OUT A, OUT B, Latency/Link Group), **AUTO-ROUTE ALL RACKS** pelo perfil da mesa, nomes e cores da mesa via OSC (X32/M32/X Air) e os 16 **Latency Groups** (atraso em amostras, ms ou metros). |
| **SETUP** | Interface de áudio, entradas MIDI, escanear plugins, Hot Plugins, User Keys, pastas (autosave, perfis) e log. |
| **Lateral** | 12 **HOT PLUGINS** (atalho para a janela de um plugin) e 16 **USER KEYS** (ação + tecla + MIDI learn). Clique direito configura. |

### Plugins (sem travar)
Não é preciso escanear. Clique num slot vazio: aparecem **todos os plugins instalados**, separados por fabricante. O app só lê
as pastas, sem abrir nenhum plugin. Cada plugin é aberto e verificado só quando você escolhe ele. Se algum derrubar o app,
na próxima abertura ele aparece marcado com ⚠. Em SETUP: **ATUALIZAR LISTA DE PLUGINS**, **ADICIONAR PASTA** e o
escaneamento completo antigo (lento, opcional).

### Atalhos
- Clique num slot abre/fecha a janela do plugin; **Alt/Shift + clique** = bypass; clique direito = menu (inserir, substituir, mover, hot plugin, remover).
- Clique no nome de um rack seleciona; clicar de novo abre a página RACK.
- **F1-F6** trocam de página, **F11** ou **Ctrl+F** = tela cheia, **Ctrl+Shift+S** = salvar show como.
- User keys de fábrica: ← → snapshot anterior/próximo, Ctrl+S store, Ctrl+Z undo, T tap, M mute all, ↑ ↓ rack, Esc fecha janelas.
- MIDI Program Change chama o snapshot (número automático = posição na lista, ou o definido em **MIDI PC**).

### Automix (no lugar do "Dugan")
Automixer de divisão de ganho próprio: cada rack com **AUTOMIX** ligado em modo **AUTO** recebe
`ganho = √(peso × potência / soma das potências)`. Com isso o ganho total fica constante, como nos automixers de microfone.
O modo **MAN** deixa o ganho fixo em 0 dB, **MUTE** silencia o rack e o **WEIGHT** dá prioridade de -15 a +15 dB. No silêncio,
os ganhos ficam como estavam (last mic hold).

### Salvamento
O show é salvo sozinho 3 s depois de qualquer mudança (`%APPDATA%\MixAoVivo\Autosave`) e guarda uma cópia no
**histórico** a cada 5 minutos (as últimas 50 cópias, em MENU > Histórico). Shows ficam em `Documentos\Mix Ao Vivo\Shows` e presets de rack em `%APPDATA%\MixAoVivo\Rack Presets`.

## Por que a latência é baixa

- O callback de áudio **nunca** aloca memória, nunca trava e nunca acessa o disco.
- Plugins são trocados por ponteiro atômico e só são destruídos depois de 2 ciclos de áudio.
- Ganhos usam rampa, sem estalos. A compensação de latência usa linhas de atraso pré-alocadas.
- **Use ASIO no Windows** (veja abaixo) ou Core Audio no Mac, com buffer de 64 ou 128 amostras.

## Compilar no Windows

Requisitos: Visual Studio 2022 com "Desenvolvimento para desktop com C++" (já instalado neste notebook).

```powershell
cmake -S C:\MixAoVivo -B C:\MixAoVivo\build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build C:\MixAoVivo\build
```
Rode isso no **Developer PowerShell for VS 2022**. O app sai em `build\MixAoVivo_artefacts\Release\Mix Ao Vivo.exe`.

### Ativar o ASIO (fortemente recomendado)
Sem ASIO, o Windows usa o driver genérico (WASAPI), que tem latência maior e normalmente não enxerga todos
os canais de uma mesa USB.
1. Baixe o **ASIO SDK** no site da Steinberg (steinberg.net/developers) e aceite a licença.
2. Extraia para `C:\MixAoVivo\external\asiosdk` (deve existir `external\asiosdk\common\iasiodrv.h`).
3. Rode de novo os dois comandos `cmake` acima. A mensagem `ASIO ATIVADO` aparece na configuração.

## Compilar no Mac

Requisitos: Xcode (App Store) e CMake (`brew install cmake`).
```bash
cmake -S . -B build -G Xcode
cmake --build build --config Release
```
O JUCE é baixado automaticamente se `external/JUCE` não existir. O app sai em
`build/MixAoVivo_artefacts/Release/Mix Ao Vivo.app` e é universal (Apple Silicon e Intel).

**Sem Mac por perto?** Suba o projeto para o GitHub: o workflow [.github/workflows/build.yml](.github/workflows/build.yml)
compila Mac e Windows sozinho, e os apps ficam em *Actions > Artifacts*. Como o app não é assinado, na primeira
vez abra com botão direito > *Abrir* (ou rode `xattr -dr com.apple.quarantine "Mix Ao Vivo.app"`).

## Diagnóstico

- Log: `%APPDATA%\MixAoVivo\MixAoVivo.log` (Windows) / `~/Library/Logs/MixAoVivo/MixAoVivo.log` (Mac).
  Lista drivers, dispositivos e erros.
- Autoteste: `"Mix Ao Vivo.exe" --autotest --plugin="C:\caminho\plugin.vst3"` cria racks e testa plugin, snapshots,
  recall safe, undo e salvar/abrir. O resultado vai para o log e as capturas de todas as páginas para `%APPDATA%\MixAoVivo\autotest`.

## Estrutura do código

```
Source/
  Engine/     RackEngine (callback de áudio, 64 racks, plugins, latência, automix, BPM, MIDI), Rack
  Show/       Show: snapshots, scope, recall safe, link groups, hot plugins, user keys, autosave/histórico
  Profiles/   perfis de mesas (JSON) e AutoRouter (Auto-Route All Racks)
  Remote/     ConsoleRemote: OSC para X32/M32/X Air
  UI/         MainComponent (tela 1920x1050 escalada), TopBar/SidePanel, Overview, Rack, Show, Patch, Setup
Resources/    profiles.json, icon.png
```

## Licença

**Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.** Software proprietário: o código está visível
só para consulta. É proibido copiar, modificar, compilar ou distribuir sem autorização por escrito. Veja `LICENSE`.

O Mix Ao Vivo usa o framework **JUCE 8** (licença JUCE 8 EULA, plano Personal) e o ASIO SDK da Steinberg, cada um
com a licença dos seus autores.

## Instaladores

### Windows
Clique duas vezes em `Installer\Gerar_instalador_Windows.bat`. Ele compila o app e gera
`build\Instalador\MixAoVivo-Setup-<versão>.exe`.
- O instalador é próprio, sem programas extras, e já traz o app dentro.
- Instala para o usuário atual, em `%LOCALAPPDATA%\Programs\Mix Ao Vivo`, sem pedir administrador.
- Cria os atalhos no Menu Iniciar e na Área de Trabalho e aparece em *Aplicativos instalados*, de onde dá para desinstalar.
- Se uma versão já estiver instalada, ele atualiza. Shows e ajustes continuam.
- Não precisa do "Visual C++ Redistributable": o runtime vai dentro do .exe.
- Opções: `/S` instala sem janelas, `--dir=<pasta>` escolhe a pasta e `--no-desktop` não cria o atalho na Área de Trabalho.
  Para desinstalar sem janelas: `"Desinstalar Mix Ao Vivo.exe" --uninstall /S`.

### Mac
Num Mac com `xcode-select --install` e o CMake, rode `bash Installer/mac/criar_instalador_mac.sh`.
Ele gera `build-mac/Instalador/MixAoVivo-<versão>-Mac.dmg`: um app universal, Apple Silicon + Intel, para macOS 11 ou mais novo.
Para instalar, abra o .dmg e arraste para *Aplicativos*.

Sem um Mac: suba o projeto para um repositório **privado** no GitHub e rode *Actions > Instaladores*.
O workflow fica em `.github/workflows/instaladores.yml` e gera os dois instaladores.
