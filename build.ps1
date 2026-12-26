param(
    [string]$Gpp = '',
    [string]$GameScriptsDir = ''
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Gpp) {
    $cmd = Get-Command 'i686-w64-mingw32-g++' -ErrorAction SilentlyContinue
    if (-not $cmd) { $cmd = Get-Command 'g++' -ErrorAction SilentlyContinue }
    if (-not $cmd) {
        throw "MinGW-w64 32-bit g++ not found in PATH. Pass -Gpp 'C:\path\to\g++.exe'."
    }
    $Gpp = $cmd.Source
}

$src = Join-Path $root 'src\main.cpp'
$buildDir = Join-Path $root 'build'
$outAsi = Join-Path $buildDir 'HunterUpgrade.asi'

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

Write-Host "Compiling HunterUpgrade.asi with $Gpp..."
& $Gpp -O2 -Wall -Wextra -std=c++17 -shared -m32 -static -static-libgcc -static-libstdc++ '-Wl,--kill-at' -o $outAsi $src
if ($LASTEXITCODE -ne 0) {
    throw "Compilation failed with exit code $LASTEXITCODE"
}

Write-Host "Built: $outAsi"

if ($GameScriptsDir) {
    $dstAsi = Join-Path $GameScriptsDir 'HunterUpgrade.asi'
    $dstIni = Join-Path $GameScriptsDir 'HunterUpgrade.ini'
    Write-Host "Deploying to $GameScriptsDir..."
    Copy-Item -Path $outAsi -Destination $dstAsi -Force
    if (-not (Test-Path $dstIni)) {
        Copy-Item -Path (Join-Path $root 'HunterUpgrade.ini') -Destination $dstIni
    }
    Get-Item $dstAsi | Select-Object FullName, Length, LastWriteTime
}
