# SPDX-License-Identifier: GPL-3.0-or-later
# Crea el instalador y el ZIP portátil.
param([string]$Compilado, [string]$Qt, [string]$Salida)
$ErrorActionPreference = 'Stop'
$raiz = Resolve-Path "$PSScriptRoot\..\.."
$version = [regex]::Match((Get-Content "$raiz\CMakeLists.txt" -Raw), 'project\(.* VERSION ([0-9.]+) ').Groups[1].Value
New-Item -ItemType Directory -Force $Salida | Out-Null
$Salida = Resolve-Path $Salida
$app = "$env:RUNNER_TEMP\Maneja-Fotos-MX"
New-Item -ItemType Directory -Force $app | Out-Null
Copy-Item "$Compilado\maneja-fotos-mx.exe" $app
& "$Qt\bin\windeployqt.exe" --release --qmldir "$raiz\app\qml" --no-compiler-runtime "$app\maneja-fotos-mx.exe"
if ($LASTEXITCODE) { throw 'windeployqt falló' }

# Las bibliotecas de Visual C++ van junto a la app, para no exigir otro instalador.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory | Sort-Object FullName | Select-Object -Last 1
Copy-Item "$($crt.FullName)\*.dll" $app
New-Item -ItemType Directory -Force "$app\licencias" | Out-Null
Copy-Item "$raiz\LICENSE", "$raiz\TERCEROS.md", "$raiz\ffmpeg\licencias\*" "$app\licencias"

Compress-Archive "$app" "$Salida\Maneja-Fotos-MX-$version-windows-portatil.zip" -Force
$nsis = "${env:ProgramFiles(x86)}\NSIS\makensis.exe"
if (-not (Test-Path $nsis)) { choco install nsis -y --no-progress; if ($LASTEXITCODE) { throw 'No se pudo instalar NSIS' } }
& $nsis /INPUTCHARSET UTF8 "/DVERSION=$version" "/DORIGEN=$app" "/DDESTINO=$Salida\Maneja-Fotos-MX-$version-windows-instalador.exe" "$PSScriptRoot\instalador.nsi"
if ($LASTEXITCODE) { throw 'NSIS falló' }
Get-ChildItem $Salida
