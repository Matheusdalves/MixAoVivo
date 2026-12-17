# Mix Ao Vivo: instruções para o Claude

Software proprietário (veja `LICENSE`): todo arquivo novo de código começa com o aviso de copyright igual aos outros.

O dono do projeto fala **português (PT-BR)**: responda sempre em português. Ele quer tudo feito de ponta a ponta, sem
precisar mexer em nada. Se faltar alguma ferramenta, instale você mesmo e só peça ajuda no que exigir as mãos dele:
login, senha, janela de permissão do sistema ou UAC.

## O que é
Rack de plugins para show ao vivo no estilo "rack performer": 64 racks × 8 plugins (VST3, e AU no Mac), snapshots com
scope e recall safe, automix próprio, ducker, solo/PFL, anti-microfonia, patch e import de cenas do SuperRack (.sprk).
É um app **JUCE 8.0.8 / C++20 / CMake** para Windows e macOS. Uso pessoal, não comercial.

**Regras do dono:**
- Nada de nome, logo ou arte da Waves. O "Dugan" se chama **AUTOMIX**.
- Latência mínima: no callback de áudio, nada de alocação, lock ou disco.
- Interface escura, em português, imitando as fotos do SuperRack que ele mandou.

## Pedido "instale e teste" (em qualquer computador)
1. Se o projeto ainda não estiver neste computador, clone o repositório do GitHub com `git clone`.
   O login no GitHub é do dono: se o git pedir, ele entra pela janela que abrir.
   No Mac: `brew install gh` (sem Homebrew, instale-o antes), depois `gh auth login --web` (o dono confirma no navegador),
   e `gh repo clone Matheusdalves/MixAoVivo ~/MixAoVivo`. Nunca peça nem copie token.
2. Rode o script do sistema, na raiz do projeto:
   - **Windows:** `powershell -ExecutionPolicy Bypass -File scripts\instalar_e_testar.ps1`
   - **Mac:** `bash scripts/instalar_e_testar.sh`

   Os dois compilam, geram o instalador, instalam o app neste computador, rodam o autoteste e imprimem
   "N OK, M FALHA". Saem com código 0 se tudo passou.
3. Se faltar alguma coisa:
   - **Windows:** Visual Studio 2022 Community com C++:
     `winget install Microsoft.VisualStudio.2022.Community --override "--add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended --passive"`.
     O Git vem com `winget install Git.Git`.
   - **Mac:** `xcode-select --install` (abre uma janela: peça ao dono para clicar em Instalar) e o CMake
     (`brew install cmake` ou o .dmg do cmake.org).
   - O **JUCE** é baixado sozinho pelo CMake se `external/JUCE` não existir.
4. Se a compilação falhar, corrija o código. Use `#if JUCE_WINDOWS` / `#if JUCE_MAC` e não quebre o outro sistema.
   Depois rode o script de novo até passar.
5. Relate o resultado em português: onde instalou, quantos OK e FALHA, e o que corrigiu.
   Faça commit e `git push` das correções, para os outros computadores receberem.

**Estado do Mac:** em 2026-12-08 compilou e passou no MacBook Air Intel (macOS 14): 30 OK / 0 FALHA. O build universal leva cerca de 30 min num i5 de 2 núcleos.

## Logs de erro no GitHub (sempre)
**O repositório é público:** os scripts trocam o nome do usuário nas pastas (`C:\Users\<usuario>`, `/Users/<usuario>`)
antes de enviar. Nunca ponha no repositório senha, token, e-mail ou dado pessoal.
Os logs de cada computador ficam no repositório em `logs/<computador>/` (MixAoVivo.log, crash, atualizacao.log no Mac,
info.txt com sistema e versão). Assim o Claude de qualquer computador lê os erros dos outros sem pedir nada ao dono.
- Os scripts `instalar_e_testar` já enviam no fim. Depois de **qualquer** teste ou erro relatado pelo dono, rode também:
  **Windows** `powershell -ExecutionPolicy Bypass -File scripts\enviar_logs.ps1 -Mensagem "o que aconteceu"` /
  **Mac** `bash scripts/enviar_logs.sh "o que aconteceu"`.
- Antes de investigar um erro de outro computador: `git pull` e leia `logs/<computador>/`.
- Cenas do SuperRack para teste ficam em `testes/superrack/` (teste: `--autotest "--import=<cena.sprk>"`).

## Trabalho em andamento (atualize esta seção ao avançar)
**Import do SuperRack no Mac: os ajustes dos plugins Waves (AU) vêm no padrão.** No Windows (VST3) está tudo certo:
28/28 plugins com ajustes, patch, cores e nomes dos racks. No Mac os plugins são achados como AU
(`AudioUnit:Effects/aufx,SCHM,ksWV`, casando pelo 4cc), mas o estado aplicado não pega.
- O preset Waves da cena é XML. `wavesComponentChunk` (Show/SuperRackImport.h) monta o chunk
  `[tam BE][3][1][subcomp 4cc][setA/setB][tam xml]["XPst"][xml][<Bypass/>]`: é o que o WaveShell VST3 aceita no Windows.
- No Mac, `wavesPresetToAuState` embrulha esse mesmo chunk num plist ClassInfo (`data`, `manufacturer`, `name`,
  `subtype`, `type`, `version`). Até a 0.3.8 isso não funcionou.
- Desde a 0.3.9, `RackEngine::loadPlugin`/`insertPlugin` registram no log, para cada AU, as linhas
  **"AU estado padrão"**, **"AU estado da cena"** e **"AU estado depois de aplicar"** (resumo do plist via
  `mavAuStateSummary`, em Engine/AuInfo.cpp).
- **Desde a 0.3.13 (ainda sem teste no Mac):** `mavAuMergeState` (Engine/AuInfo.cpp) parte do plist padrão do próprio
  AU, procura nele o bloco da Waves (o valor com "XPst") e troca só esse bloco pelo da cena, copiando a moldura do
  padrão (bytes antes e depois, tamanho externo e ordem dos bytes big/little-endian). Se o padrão não tiver "XPst",
  põe o `data` da cena no plist padrão (mantendo as outras chaves). O log mostra **"AU estado mesclado"** (onde trocou)
  e **"AU estado a aplicar"**. Se ainda vier no padrão, compare essas linhas com "AU estado padrão".
- Plano B, se o AU não aceitar: carregar o WaveShell VST3 no Mac (o `Vst3QuickList` hoje é só `#if JUCE_WINDOWS`; no
  Mac o bundle e a ordem de bytes do cid mudam).
- Teste no Mac sem recompilar: `bash scripts/instalar_e_testar.sh --so-testar "--import=testes/superrack/SuperRack 3 vox_01.sprk"`.
  Para testar uma mudança de código no próprio Mac, rode sem `--so-testar` (compila, uns 30 min) ou
  `--sem-instalar --import=...`.
- Cores do SuperRack: só a página 2 da paleta (índices 16 a 31) e o 0 são conhecidos. O dono **não quer** completar os
  índices 1 a 15 (cenas dele só usam a página 2). Não peça print do seletor.

**BANDA AUTO** (Overview > BANDA AUTO, `Engine/BandAuto.h` + `RackEngine::BandAnalyzer`): APRENDER guarda o loudness e o
timbre (6 faixas) de cada rack; com o AUTO ligado a thread de análise (100 ms, fora do áudio) corrige volume (-9/+3 dB) e EQ
largo (+-4 dB) devagar. Mede antes da correção (sem laço). No áudio: 6 biquads + ganho por rack, sem latência.

**COPIAR / COLAR PRESET** (0.3.16, `UI/RackCopy.h` + `Show::pasteRack`/`pastePlugin`): menu do rack "Copiar preset" /
"Colar preset..." abre a janela PRESET SCOPE (opções = bits de `CopyItem`). Colar faz `pushUndo`. Plugin sozinho: menu do slot.
**Nomear na Overview** (0.3.17): clicar e segurar no nome (`Btn::onLongPress` -> `RackStrip::startRename`), TAB/Shift+TAB vai
para a faixa irmã visível. Duplo clique no nome abre a página RACK.

**CONTROLE REMOTO** (`Source/Remote/PhoneRemote*`, páginas em `Resources/`): `/` = `remote.html` (celular: volumes, cenas,
BANDA AUTO) e `/completo` = `remote_full.html` (iPad/computador: OVERVIEW com plugins, RACK, SHOW, BANDA AUTO, menu do rack).
Na `remote.html`, celular deitado (altura <= 520) = layout "land": 8 canais por página (`bankP`) e camadas em `#side`.
A `/` passa sozinha para a completa se a tela tiver 600 px ou mais no lado menor (escolha guardada no aparelho, `mavTela`).
`/api/state?full=1` devolve o estado completo (plugins `p`/`pb`, entradas, automix, ducker, anti-mic), montado só enquanto
alguém usa a tela completa. Comandos novos em `PhoneRemote::command` (bypass, rename, colour, paste, store, undo...).
Ajustes de plugin: `/api/params?k&r&s` (lista de parâmetros, `PhoneRemote::buildParams`, montada na thread de mensagens) e
o comando `param` (r, s, p = índice, v = 0..1). No celular, tocar no nome abre a tela RACK (`#prk`); na completa, botão PLUGIN.
Espelho do plugin (aba PLUGIN, padrão; LISTA = parâmetros): `/api/plugview?k&r&s&h` devolve o JPEG da janela do plugin
(`Remote/PluginMirror.h`; 204 se a assinatura `X-Frame` = h) e abre a janela no PC (`UIHost::remotePluginEditor`);
`pmouse` (t = d/m/u/w, x, y de 0 a 1) vira mouse: Windows `PostMessage` na janela filha + `SetCursorPos`, Mac `NSWindow sendEvent`
(`Common/ScreenGrab.cpp/.mm`). `plugclose` fecha só a janela que o remoto abriu (`remoteOpened`). Desde a 0.3.18 essa janela fica escondida
(`PluginWindow` com background: Windows `mavWindowToBack`, Mac fora da tela, sem barra de tarefas); `openPlugin` no PC mostra ela (`showForUser`).
Para testar a página sem o app: um servidor falso que devolve o JSON do estado basta.

## Publicar uma versão nova (atualização para os usuários)
O app procura versões em `Matheusdalves/MixAoVivo-atualizacoes`, um repositório **público** só com os instaladores.
Isso acontece sozinho 8 s depois de abrir e também em MENU > Procurar atualizações (`Source/Common/Updater.h`).

Quando o dono pedir "publique a versão":
1. Aumente a versão em `project(MixAoVivo VERSION x.y.z` no CMakeLists.txt.
2. Escreva `NOTAS/vx.y.z.md`: o que mudou, em português simples. O texto aparece para o usuário no app.
3. Rode o teste (script acima). Depois faça commit, `git tag vx.y.z` e `git push origin main vx.y.z`.
4. O workflow `.github/workflows/instaladores.yml` compila o Windows e o Mac na nuvem e publica.
   Precisa do segredo `ATUALIZACOES_TOKEN` no repositório privado.
   - Acompanhe em github.com/Matheusdalves/MixAoVivo/actions.
   - Atenção: cada versão gasta cerca de 200 dos 2000 minutos grátis por mês do GitHub, porque o Mac conta 10×.

Como a atualização funciona:
- **Windows:** o app baixa o Setup e roda `/S --launch`. O instalador espera o app fechar, instala e reabre.
- **Mac:** o app baixa o .dmg e um script troca o .app quando o app fecha, depois reabre.
- Teste a busca com `"Mix Ao Vivo" --checkupdate=<arquivo.txt>`.

## Compilar e testar à mão
- **Windows:** rode `Installer\Gerar_instalador_Windows.bat`, ou cmake com Ninja dentro do vcvars64.
  - O app fica em `build\MixAoVivo_artefacts\Release\Mix Ao Vivo.exe`.
  - O instalador fica em `build\Instalador\MixAoVivo-Setup-<versão>.exe`.
- **Mac:** rode `bash Installer/mac/criar_instalador_mac.sh`. O .dmg universal sai em `build-mac/Instalador/`.
- **Autoteste:** `"Mix Ao Vivo" --autotest --plugin=<um .vst3>`, com `--import=<cena.sprk>` opcional para testar o import
  do SuperRack.
  - O log fica em `%APPDATA%\MixAoVivo\MixAoVivo.log` no Windows e em `~/Library/Logs/MixAoVivo/MixAoVivo.log` no Mac.
  - Conte a partir da última linha `=== AUTOTESTE (racks)`.
  - O PC original dava 30 OK / 0 FALHA (33 com `--import`).
- O app fechado no meio do build impede o link: feche o "Mix Ao Vivo" antes de compilar. O autosave guarda o show.

## Armadilhas conhecidas
- **Textos com acento** precisam do sufixo `"..."_t` (Common/Text.h). Rode `python scripts/fix_utf8.py Source` depois de
  editar. Nunca ponha `\n` dentro de um literal `_t`: use `juce::String::charToString (10)`.
- **Arquivos sem JUCE** (`Engine/AuInfo.cpp`, `Common/ScreenGrab.cpp`, `.mm`): nada de acento em texto, senão o fix_utf8 põe `_t` e o build do Mac
  quebra (no Windows esse código nem compila). Depois de publicar, confira se o `versao.json` tem **os dois** instaladores.
- **No Git Bash**, `/S` vira um caminho. Teste o instalador pelo PowerShell.
- **Leitura de plugins:** é feita num processo separado (`--describe`), para um plugin que trava não derrubar o app.
  - O WaveShell (Waves) é lido rapidamente por `Engine/Vst3QuickList.h`, porque a leitura completa do JUCE leva mais de 10 min.
  - Plugins que travam vão para a lista de bloqueados.
- **Instalador Windows:** é próprio (Installer/Setup.cpp).
  - Instala por usuário em `%LOCALAPPDATA%\Programs\Mix Ao Vivo`, sem pedir admin.
  - Opções: `/S`, `--dir=`, `--no-desktop`, `--uninstall`, `--snapshot=<pasta>` (grava as telas em PNG) e `--testgui=<pasta>`.
- **Runtime do MSVC:** é estático, então não precisa do VC++ Redistributable.
- **ASIO:** o SDK fica em `external/asiosdk`, **fora do Git** (a licença da Steinberg proíbe redistribuir e o repositório é
  público). O CMake baixa sozinho de steinberg.net/asiosdk se a pasta não existir; na nuvem (`-DMAV_ASIO_REQUIRED=ON`)
  a falha do download para o build. Sem ele, o app compila só com WASAPI.

## Mapa do código
| Área | Onde |
|---|---|
| Áudio | `Source/Engine` (RackEngine, LiveTools, BandAuto, SoloMonitor, PluginCatalog, Vst3QuickList) |
| Show, snapshots e import SuperRack | `Source/Show` (Show, SqliteReader, SuperRackImport) |
| Telas | `Source/UI` (MainComponent tem o autoteste em `runSelfTest` e a atualização em `checkForUpdates`, Overview, Rack, Show, Patch, Setup e Theme) |
| Perfis de mesa e OSC | `Source/Profiles`, `Source/Remote` |
| Instaladores | `Installer/` e `scripts/` |
