#!/bin/bash
# Mix Ao Vivo - compila, gera o .dmg, instala em /Applications e roda o autoteste (Mac).
# Uso (Terminal, na pasta do projeto):   bash scripts/instalar_e_testar.sh
# Opções: --sem-instalar (testa o build sem instalar)   --plugin=/caminho/algum.vst3
#         --so-testar (não compila: testa o app já instalado)   --import=<cena.sprk> (testa o import do SuperRack)
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
INSTALAR=1; PLUGIN=""; COMPILAR=1; IMPORT=""
for a in "$@"; do
    case "$a" in
        --sem-instalar) INSTALAR=0 ;;
        --plugin=*) PLUGIN="${a#--plugin=}" ;;
        --so-testar) COMPILAR=0; INSTALAR=0 ;;
        --import=*) IMPORT="${a#--import=}"; [ "${IMPORT#/}" = "$IMPORT" ] && IMPORT="$ROOT/$IMPORT" ;;
    esac
done
passo() { echo ""; echo "==> $1"; }

if [ "$COMPILAR" = 1 ]; then
    passo "Compilando e gerando o .dmg"
    bash "$ROOT/Installer/mac/criar_instalador_mac.sh"
    DMG="$(ls -t "$ROOT"/build-mac/Instalador/*.dmg | head -1)"
    APP="$ROOT/build-mac/MixAoVivo_artefacts/Release/Mix Ao Vivo.app"
else
    APP="/Applications/Mix Ao Vivo.app"; [ -d "$APP" ] || APP="$HOME/Applications/Mix Ao Vivo.app"
    [ -d "$APP" ] || { echo "ERRO: app não instalado (rode sem --so-testar)"; exit 1; }
    echo "Testando o app instalado: $APP"
fi

if [ "$INSTALAR" = 1 ]; then
    passo "Instalando em /Applications"
    pkill -x "Mix Ao Vivo" 2>/dev/null || true
    MNT="$(mktemp -d)"
    hdiutil attach "$DMG" -nobrowse -quiet -mountpoint "$MNT"
    DEST="/Applications"; [ -w "$DEST" ] || DEST="$HOME/Applications"
    mkdir -p "$DEST"
    rm -rf "$DEST/Mix Ao Vivo.app"
    cp -R "$MNT/Mix Ao Vivo.app" "$DEST/"
    hdiutil detach "$MNT" -quiet || true
    xattr -dr com.apple.quarantine "$DEST/Mix Ao Vivo.app" 2>/dev/null || true
    APP="$DEST/Mix Ao Vivo.app"
    echo "Instalado em: $APP"
fi

passo "Rodando o autoteste (alguns minutos; o app abre e fecha sozinho)"
if [ -z "$PLUGIN" ]; then
    PLUGIN="$(ls -d /Library/Audio/Plug-Ins/VST3/*.vst3 "$HOME"/Library/Audio/Plug-Ins/VST3/*.vst3 2>/dev/null | grep -v WaveShell | head -1 || true)"
fi
ARGS=(--autotest)
[ -n "$PLUGIN" ] && { ARGS+=("--plugin=$PLUGIN"); echo "Plugin de teste: $PLUGIN"; }
[ -n "$IMPORT" ] && { ARGS+=("--import=$IMPORT"); echo "Cena do SuperRack: $IMPORT"; }
LOG="$HOME/Library/Logs/MixAoVivo/MixAoVivo.log"
ANTES=0; [ -f "$LOG" ] && ANTES=$(wc -l < "$LOG")
pkill -x "Mix Ao Vivo" 2>/dev/null || true
"$APP/Contents/MacOS/Mix Ao Vivo" "${ARGS[@]}" &
PID=$!
# o app fica aberto no fim do autoteste (na página RACK): espera as marcas de fim no log e fecha
FIMEM=0
for _ in $(seq 1 450); do
    kill -0 $PID 2>/dev/null || break
    sleep 2
    NOVAS="$(tail -n +$((ANTES + 1)) "$LOG" 2>/dev/null || true)"
    if printf "%s" "$NOVAS" | grep -q "=== FIM DO ENCAIXE ===\|=== FIM DO IMPORT ==="; then sleep 2; break; fi
    if printf "%s" "$NOVAS" | grep -q "=== FIM DO AUTOTESTE ==="; then
        [ "$FIMEM" = 0 ] && FIMEM=$SECONDS
        [ $((SECONDS - FIMEM)) -gt 90 ] && break
    fi
done
kill $PID 2>/dev/null || true

[ -f "$LOG" ] || LOG="$(find "$HOME/Library" -name MixAoVivo.log 2>/dev/null | head -1)"
SEC="$(awk '/=== AUTOTESTE \(racks\)/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' "$LOG")"
OK="$(printf "%s" "$SEC" | grep -c '^  OK   ' || true)"
FALHAS="$(printf "%s" "$SEC" | grep '^  FALHA ' || true)"
NF="$(printf "%s" "$FALHAS" | grep -c . || true)"

passo "Resultado"
[ -n "$FALHAS" ] && echo "$FALHAS"
if printf "%s" "$SEC" | grep -q "FIM DO AUTOTESTE"; then FIM=1; else FIM=0; echo "(o autoteste NÃO chegou ao fim)"; fi
echo "$OK OK, $NF FALHA"
echo "Log: $LOG"
if [ -n "$IMPORT" ]; then
    passo "Estado dos plugins AU no import"
    tail -n +$((ANTES + 1)) "$LOG" | grep -E "AU estado|não pôde ser convertido|=== FIM DO IMPORT" | head -80 || true
fi
# manda os logs para o GitHub (logs/<computador>/): o Claude de outro computador lê sem pedir nada
bash "$(dirname "$0")/enviar_logs.sh" "autoteste: $OK OK, $NF FALHA" || true
[ "$NF" = 0 ] && [ "$FIM" = 1 ]
