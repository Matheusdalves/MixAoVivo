# Mix Ao Vivo - compila, gera o instalador, instala neste PC e roda o autoteste (Windows).
# Uso (PowerShell, na pasta do projeto):   powershell -ExecutionPolicy Bypass -File scripts\instalar_e_testar.ps1
# Opções: -SemInstalar (testa o build sem instalar)   -Plugin "C:\...\algum.vst3"
param([switch]$SemInstalar, [string]$Plugin = "")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

function Passo($t) { Write-Host ""; Write-Host "==> $t" -ForegroundColor Cyan }

# ---- Visual Studio (C++) ----
Passo "Procurando o Visual Studio com C++"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "Falta o Visual Studio 2022 com 'Desenvolvimento para desktop com C++' (https://visualstudio.microsoft.com/pt-br/downloads/ - Community é grátis)." }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "O Visual Studio está instalado, mas sem C++. Abra o Visual Studio Installer e marque 'Desenvolvimento para desktop com C++'." }
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"

# ---- Compilar (app + instalador) ----
Passo "Compilando (a primeira vez demora; o JUCE é baixado sozinho se faltar)"
$build = Join-Path $root "build"
$cmd = "call `"$vcvars`" >nul && cmake -S `"$root`" -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build `"$build`""
cmd /c $cmd
if ($LASTEXITCODE -ne 0) { throw "Erro na compilação (veja as mensagens acima)." }
$setup = Get-ChildItem (Join-Path $build "Instalador") -Filter "MixAoVivo-Setup-*.exe" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
Write-Host "Instalador: $($setup.FullName)"

# ---- Instalar ----
$exe = Join-Path $build "MixAoVivo_artefacts\Release\Mix Ao Vivo.exe"
if (-not $SemInstalar) {
    Passo "Instalando neste PC"
    $p = Start-Process $setup.FullName -ArgumentList "/S" -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "O instalador falhou (código $($p.ExitCode))." }
    $loc = (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\MixAoVivo").InstallLocation
    $exe = Join-Path $loc "Mix Ao Vivo.exe"
    Write-Host "Instalado em: $loc"
}

# ---- Autoteste ----
Passo "Rodando o autoteste (alguns minutos; o app abre e fecha sozinho)"
if (-not $Plugin) {
    $cands = @("$env:CommonProgramFiles\VST3\Bertom_AirShelf.vst3") + (Get-ChildItem "$env:CommonProgramFiles\VST3" -Filter *.vst3 -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike "WaveShell*" } | ForEach-Object FullName)
    $Plugin = $cands | Where-Object { Test-Path $_ } | Select-Object -First 1
}
$args2 = "--autotest"; if ($Plugin) { $args2 += " `"--plugin=$Plugin`""; Write-Host "Plugin de teste: $Plugin" }
Get-Process -Name "Mix Ao Vivo" -ErrorAction SilentlyContinue | Stop-Process -Force
$log = Join-Path $env:APPDATA "MixAoVivo\MixAoVivo.log"
$antes = if (Test-Path $log) { (Get-Content $log -Encoding UTF8).Count } else { 0 }
$t = Start-Process $exe -ArgumentList $args2 -PassThru
# o app fica aberto no fim do autoteste (na página RACK): espera as marcas de fim no log e fecha
$limite = (Get-Date).AddMinutes(15); $fimEm = $null
while ((Get-Date) -lt $limite -and -not $t.HasExited) {
    Start-Sleep 2
    $novas = @(Get-Content $log -Encoding UTF8 | Select-Object -Skip $antes)
    if ($novas -like "*=== FIM DO ENCAIXE ===*" -or $novas -like "*=== FIM DO IMPORT ===*") { Start-Sleep 2; break }
    if ($novas -like "*=== FIM DO AUTOTESTE ===*") { if (-not $fimEm) { $fimEm = Get-Date } elseif (((Get-Date) - $fimEm).TotalSeconds -gt 90) { break } }
}
if (-not $t.HasExited) { Stop-Process -Id $t.Id -Force }

$lines = Get-Content $log -Encoding UTF8
$start = ($lines | Select-String "=== AUTOTESTE \(racks\)" | Select-Object -Last 1).LineNumber
$sec = $lines[($start - 1)..($lines.Count - 1)]
$ok = ($sec | Where-Object { $_ -like "  OK   *" }).Count
$falhas = $sec | Where-Object { $_ -like "  FALHA *" }
$fim = ($sec | Where-Object { $_ -like "*FIM DO AUTOTESTE*" }).Count -gt 0

Passo "Resultado"
$falhas | ForEach-Object { Write-Host $_ -ForegroundColor Red }
Write-Host "$ok OK, $($falhas.Count) FALHA$(if (-not $fim) { ' (o autoteste NÃO chegou ao fim)' })"
Write-Host "Log: $log"
# manda os logs para o GitHub (logs/<computador>/): o Claude de outro computador lê sem pedir nada
& (Join-Path $PSScriptRoot "enviar_logs.ps1") -Mensagem "autoteste: $ok OK, $($falhas.Count) FALHA"
if ($falhas.Count -gt 0 -or -not $fim) { exit 1 }
exit 0
