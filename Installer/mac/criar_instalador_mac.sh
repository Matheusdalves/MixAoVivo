#!/bin/bash
# ---------------------------------------------------------------------------------------------
# Mix Ao Vivo - gera o app para Mac (Apple Silicon + Intel, macOS 11 ou mais novo)
# e o instalador .dmg (janela com o app e o atalho "Aplicativos" para arrastar).
#
# Como usar, num Mac:
#   1) Instale as ferramentas (uma vez só):   xcode-select --install
#                                             e o CMake: https://cmake.org/download  (ou: brew install cmake)
#   2) Copie a pasta MixAoVivo inteira para o Mac (com external/JUCE dentro).
#   3) No Terminal:   bash MixAoVivo/Installer/mac/criar_instalador_mac.sh
#
# Resultado: MixAoVivo/build-mac/Instalador/MixAoVivo-<versão>-Mac.dmg
#
# Opcional (para não aparecer o aviso de "desenvolvedor não identificado"; precisa de conta Apple Developer):
#   MAV_SIGN_ID="Developer ID Application: Seu Nome (TEAMID)"  assinatura
#   MAV_NOTARY_PROFILE="perfil"   notarização (criado antes com: xcrun notarytool store-credentials perfil)
# ---------------------------------------------------------------------------------------------
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT="$(pwd)"

if ! xcode-select -p >/dev/null 2>&1; then
    echo "Faltam as ferramentas da Apple. Rode:  xcode-select --install   e depois rode este script de novo."
    exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
    for c in /Applications/CMake.app/Contents/bin /opt/homebrew/bin /usr/local/bin; do
        [ -x "$c/cmake" ] && export PATH="$c:$PATH"
    done
fi
command -v cmake >/dev/null 2>&1 || { echo "Falta o CMake: baixe em https://cmake.org/download (ou: brew install cmake)."; exit 1; }

VERSION="$(sed -nE 's/^project\(MixAoVivo VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)"
BUILD="$ROOT/build-mac"
JOBS="$(sysctl -n hw.ncpu)"
GEN=()
command -v ninja >/dev/null 2>&1 && GEN=(-G Ninja)

echo "==> Compilando o Mix Ao Vivo $VERSION (Apple Silicon + Intel)..."
cmake -S "$ROOT" -B "$BUILD" ${GEN[@]+"${GEN[@]}"} -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
KEEP=(); [ ${#GEN[@]} -gt 0 ] && KEEP=(-- -k 0)   # mostra todos os erros de uma vez
cmake --build "$BUILD" --config Release --target MixAoVivo -j "$JOBS" ${KEEP[@]+"${KEEP[@]}"}

APP="$BUILD/MixAoVivo_artefacts/Release/Mix Ao Vivo.app"
[ -d "$APP" ] || { echo "O app não foi gerado ($APP)."; exit 1; }

# o app precisa rodar nos dois tipos de Mac: chip Apple (arm64) e Intel (x86_64)
ARCHS="$(lipo -archs "$APP/Contents/MacOS/Mix Ao Vivo")"
echo "Arquiteturas do app: $ARCHS"
case "$ARCHS" in
    *arm64*x86_64*|*x86_64*arm64*) echo "OK: app universal (chip Apple + Intel)" ;;
    *) echo "ERRO: o app não saiu universal (tem só: $ARCHS)"; exit 1 ;;
esac

echo "==> Assinando..."
if [ -n "${MAV_SIGN_ID:-}" ]; then
    codesign --force --deep --options runtime --timestamp --sign "$MAV_SIGN_ID" "$APP"
else
    codesign --force --deep --sign - "$APP"     # assinatura local (obrigatória no Apple Silicon)
fi

echo "==> Montando o instalador .dmg..."
STAGE="$BUILD/dmg"
OUT="$BUILD/Instalador/MixAoVivo-$VERSION-Mac.dmg"
rm -rf "$STAGE"; mkdir -p "$STAGE" "$BUILD/Instalador"
cp -R "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Aplicativos"
cat > "$STAGE/LEIA-ME.txt" <<TXT
MIX AO VIVO $VERSION - rack de plugins para show ao vivo

INSTALAR: arraste "Mix Ao Vivo" para a pasta "Aplicativos".

PRIMEIRA VEZ: o Mac pode avisar que o app é de um "desenvolvedor não identificado".
  Abra Ajustes do Sistema > Privacidade e Segurança > "Abrir mesmo assim"
  (ou clique com o botão direito no app > Abrir > Abrir).
  Permita o acesso ao microfone: é assim que o app recebe o áudio da interface/mesa.

REMOVER: apague "Mix Ao Vivo" da pasta Aplicativos.
  Ajustes e autosave ficam em ~/Library/MixAoVivo
  (pode apagar se quiser) e os shows em Documentos/Mix Ao Vivo.

Plugins: AU e VST3 (em /Library/Audio/Plug-Ins). No Mac use Core Audio, buffer 64 ou 128.
TXT
rm -f "$OUT"
hdiutil create -volname "Mix Ao Vivo $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$OUT" >/dev/null

if [ -n "${MAV_SIGN_ID:-}" ]; then
    codesign --force --sign "$MAV_SIGN_ID" "$OUT"
    if [ -n "${MAV_NOTARY_PROFILE:-}" ]; then
        echo "==> Notarizando (pode levar alguns minutos)..."
        xcrun notarytool submit "$OUT" --keychain-profile "$MAV_NOTARY_PROFILE" --wait
        xcrun stapler staple "$OUT"
    fi
fi

echo ""
echo "PRONTO: $OUT"
open -R "$OUT" 2>/dev/null || true
