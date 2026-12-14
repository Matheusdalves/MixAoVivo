# Envia os logs do Mix Ao Vivo deste computador para o repositório (pasta logs/<computador>/),
# para o Claude de qualquer outro computador ler os erros sem precisar pegar nada à mão.
# O repositório é público: o nome do usuário é trocado por <usuario> antes de enviar.
# Uso: powershell -ExecutionPolicy Bypass -File scripts\enviar_logs.ps1 [-Mensagem "o que aconteceu"]
param([string]$Mensagem = "")
$ErrorActionPreference = "Continue"
$raiz = Split-Path -Parent $PSScriptRoot
$pc = ($env:COMPUTERNAME).ToLower()
$dest = Join-Path $raiz "logs\$pc"
New-Item -ItemType Directory -Force $dest | Out-Null

$pasta = Join-Path $env:APPDATA "MixAoVivo"
foreach ($nome in @("MixAoVivo.log", "MixAoVivo_crash.log", "PluginScanCrash.txt")) {
    $f = Join-Path $pasta $nome
    if (Test-Path $f) {
        # só o fim do log (o arquivo inteiro cresce muito)
        # o repositório é público: tira o nome do usuário do Windows (pastas C:\Users\<nome>)
        Get-Content $f -Encoding UTF8 -Tail 4000 |
            ForEach-Object { $_ -replace '(?i)\\Users\\[^\\\s"]+', '\Users\<usuario>' } |
            Set-Content (Join-Path $dest $nome) -Encoding UTF8
    }
}
$versao = ""
$exe = Join-Path $env:LOCALAPPDATA "Programs\Mix Ao Vivo\Mix Ao Vivo.exe"
if (Test-Path $exe) { $versao = (Get-Item $exe).VersionInfo.ProductVersion }
@(
    "computador: $env:COMPUTERNAME",
    "sistema: Windows $([Environment]::OSVersion.Version)",
    "app instalado: $versao",
    "enviado em: $(Get-Date -Format 'yyyy-MM-dd HH:mm')",
    "observacao: $Mensagem"
) | Set-Content (Join-Path $dest "info.txt") -Encoding UTF8

Push-Location $raiz
git add -- "logs/$pc" | Out-Null
git diff --cached --quiet -- "logs/$pc"
if ($LASTEXITCODE -ne 0) {
    git commit -q -m "Logs de $pc ($(Get-Date -Format 'yyyy-MM-dd HH:mm'))" -- "logs/$pc"
    git pull -q --rebase --autostash origin main
    git push -q origin HEAD:main
    if ($LASTEXITCODE -eq 0) { Write-Host "Logs enviados para o GitHub: logs/$pc" } else { Write-Host "Não consegui enviar os logs (git push falhou)." -ForegroundColor Yellow }
} else { Write-Host "Logs sem novidade." }
Pop-Location
