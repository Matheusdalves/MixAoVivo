# Mix Ao Vivo: instruções para o Claude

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
1. Se o projeto ainda não estiver neste computador, clone o repositório do GitHub (privado) com `git clone`.
   O login no GitHub é do dono: se o git pedir, ele entra pela janela que abrir.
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
Os logs de cada computador ficam no repositório em `logs/<computador>/` (MixAoVivo.log, crash, atualizacao.log no Mac,
info.txt com sistema e versão). Assim o Claude de qualquer computador lê os erros dos outros sem pedir nada ao dono.
- Os scripts `instalar_e_testar` já enviam no fim. Depois de **qualquer** teste ou erro relatado pelo dono, rode também:
  **Windows** `powershell -ExecutionPolicy Bypass -File scripts\enviar_logs.ps1 -Mensagem "o que aconteceu"` /
  **Mac** `bash scripts/enviar_logs.sh "o que aconteceu"`.
- Antes de investigar um erro de outro computador: `git pull` e leia `logs/<computador>/`.
- Cenas do SuperRack para teste ficam em `testes/superrack/` (teste: `--autotest "--import=<cena.sprk>"`).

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
- **Arquivos sem JUCE** (`Engine/AuInfo.cpp`, `.mm`): nada de acento em texto, senão o fix_utf8 põe `_t` e o build do Mac
  quebra (no Windows esse código nem compila). Depois de publicar, confira se o `versao.json` tem **os dois** instaladores.
- **No Git Bash**, `/S` vira um caminho. Teste o instalador pelo PowerShell.
- **Leitura de plugins:** é feita num processo separado (`--describe`), para um plugin que trava não derrubar o app.
  - O WaveShell (Waves) é lido rapidamente por `Engine/Vst3QuickList.h`, porque a leitura completa do JUCE leva mais de 10 min.
  - Plugins que travam vão para a lista de bloqueados.
- **Instalador Windows:** é próprio (Installer/Setup.cpp).
  - Instala por usuário em `%LOCALAPPDATA%\Programs\Mix Ao Vivo`, sem pedir admin.
  - Opções: `/S`, `--dir=`, `--no-desktop`, `--uninstall`, `--snapshot=<pasta>` (grava as telas em PNG) e `--testgui=<pasta>`.
- **Runtime do MSVC:** é estático, então não precisa do VC++ Redistributable.
- **ASIO:** o SDK fica em `external/asiosdk` (incluído no repositório privado). Sem ele, o app compila só com WASAPI.

## Mapa do código
| Área | Onde |
|---|---|
| Áudio | `Source/Engine` (RackEngine, LiveTools, SoloMonitor, PluginCatalog, Vst3QuickList) |
| Show, snapshots e import SuperRack | `Source/Show` (Show, SqliteReader, SuperRackImport) |
| Telas | `Source/UI` (MainComponent tem o autoteste em `runSelfTest` e a atualização em `checkForUpdates`, Overview, Rack, Show, Patch, Setup e Theme) |
| Perfis de mesa e OSC | `Source/Profiles`, `Source/Remote` |
| Instaladores | `Installer/` e `scripts/` |
