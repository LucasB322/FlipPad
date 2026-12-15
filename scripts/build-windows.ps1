<#
 Compila o FlipPad para Windows (MSVC + Qt 6.4 ou mais novo), roda os testes e gera
 dist\FlipPad-windows-x64.zip com o flippad.exe e as DLLs do Qt.

 Requisitos: Visual Studio 2019/2022 (carga de trabalho "Desenvolvimento para desktop com C++"),
 CMake 3.21+ e o Qt para MSVC 64 bits (instalador oficial do Qt ou aqtinstall).

 Uso (PowerShell):
   .\scripts\build-windows.ps1 -QtDir "C:\Qt\6.5.3\msvc2019_64"
   .\scripts\build-windows.ps1 -QtDir "C:\Qt\6.8.0\msvc2022_64" -Generator "Visual Studio 17 2022" -SkipTests
#>
param(
    [Parameter(Mandatory = $true)][string]$QtDir,
    [string]$Generator = "Visual Studio 17 2022",
    [switch]$SkipTests
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$deploy = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path $deploy)) { throw "QtDir inválido: não encontrei $deploy" }

$build = Join-Path $root "build-win"
cmake -S $root -B $build -G $Generator -A x64 "-DCMAKE_PREFIX_PATH=$QtDir" -DFLIPPAD_BUILD_TOOLS=OFF
if ($LASTEXITCODE -ne 0) { throw "falha ao configurar o CMake" }
cmake --build $build --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "falha ao compilar" }

if (-not $SkipTests) {
    $env:PATH = "$(Join-Path $QtDir 'bin');$env:PATH"   # os testes precisam das DLLs do Qt
    ctest --test-dir $build -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { Write-Warning "alguns testes falharam (o .exe será gerado mesmo assim)" }
}

$dist = Join-Path $root "dist\FlipPad"
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item (Join-Path $build "src\app\Release\flippad.exe") $dist
& $deploy --release --qmldir (Join-Path $root "qml") --no-translations (Join-Path $dist "flippad.exe")
if ($LASTEXITCODE -ne 0) { throw "falha no windeployqt" }

$zip = Join-Path $root "dist\FlipPad-windows-x64.zip"
Compress-Archive -Path (Join-Path $dist "*") -DestinationPath $zip -Force
Write-Host "Pronto: $zip"
Write-Host "Se o Windows reclamar de VCRUNTIME140.dll, instale o 'Microsoft Visual C++ Redistributable x64'."
