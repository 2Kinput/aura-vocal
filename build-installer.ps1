# Compila o plugin em Release e gera o instalador em dist\
$ErrorActionPreference = "Stop"
$root  = $PSScriptRoot
$cmake = Join-Path $root "..\.tools\cmake-4.4.5-windows-x86_64\bin\cmake.exe"
$iscc  = @(
    (Join-Path $root "..\.tools\InnoSetup\ISCC.exe"),
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $iscc) { throw "Inno Setup 6 nao encontrado. Instale em https://jrsoftware.org/isdl.php" }

& $cmake -S $root -B "$root\build" -G "Visual Studio 18 2026" -A x64
& $cmake --build "$root\build" --config Release --target AuraVocal_VST3 AuraVocal_Standalone --parallel
if ($LASTEXITCODE -ne 0) { throw "Falha na compilacao" }

& $iscc "$root\Installer\AuraVocal.iss"
if ($LASTEXITCODE -ne 0) { throw "Falha ao gerar o instalador" }

Get-ChildItem "$root\dist\*.exe" | Select-Object Name, @{ n = "MB"; e = { [math]::Round($_.Length / 1MB, 1) } }
