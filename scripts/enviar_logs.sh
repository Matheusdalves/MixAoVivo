#!/bin/bash
# Envia os logs do Mix Ao Vivo deste Mac para o repositório (pasta logs/<computador>/),
# para o Claude de qualquer outro computador ler os erros sem precisar pegar nada à mão.
# O repositório é público: o nome do usuário é trocado por <usuario> antes de enviar.
# Uso: bash scripts/enviar_logs.sh ["o que aconteceu"]
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
PC="$(scutil --get LocalHostName 2>/dev/null || hostname -s)"
PC="$(printf "%s" "$PC" | tr '[:upper:]' '[:lower:]')"
DEST="$RAIZ/logs/$PC"
mkdir -p "$DEST"

PASTA="$HOME/Library/Logs/MixAoVivo"
for nome in MixAoVivo.log atualizacao.log MixAoVivo_crash.log PluginScanCrash.txt; do
    for f in "$PASTA/$nome" "$HOME/Library/Application Support/MixAoVivo/$nome"; do
        # o repositório é público: tira o nome do usuário do Mac (pastas /Users/<nome>)
        [ -f "$f" ] && tail -n 4000 "$f" | sed "s|/Users/[^/ ]*|/Users/<usuario>|g" > "$DEST/$nome" && break
    done
done
APP="/Applications/Mix Ao Vivo.app"
VER="$(defaults read "$APP/Contents/Info" CFBundleShortVersionString 2>/dev/null)"
{
    echo "computador: $PC"
    echo "sistema: macOS $(sw_vers -productVersion) $(uname -m)"
    echo "app instalado: $VER"
    echo "enviado em: $(date '+%Y-%m-%d %H:%M')"
    echo "observacao: $1"
} > "$DEST/info.txt"

cd "$RAIZ" || exit 1
git add -- "logs/$PC"
if ! git diff --cached --quiet -- "logs/$PC"; then
    git commit -q -m "Logs de $PC ($(date '+%Y-%m-%d %H:%M'))" -- "logs/$PC"
    git pull -q --rebase --autostash origin main
    if git push -q origin HEAD:main; then echo "Logs enviados para o GitHub: logs/$PC"; else echo "Não consegui enviar os logs (git push falhou)."; fi
else
    echo "Logs sem novidade."
fi
