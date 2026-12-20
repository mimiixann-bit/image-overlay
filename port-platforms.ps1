# Jalankan dari D:\image-overlay:  powershell -ExecutionPolicy Bypass -File .\port-platforms.ps1
$ErrorActionPreference = 'Stop'

if (-not (Test-Path .git)) { throw "Jalankan skrip ini dari root repo (D:\image-overlay)." }

$wfDir = Join-Path (Get-Location) '.github\workflows'
New-Item -ItemType Directory -Force $wfDir | Out-Null

# Nonaktifkan workflow lama supaya tidak build dobel
Get-ChildItem $wfDir -Include *.yml,*.yaml -File -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -ne 'multi-platform.yml' } |
    ForEach-Object { Rename-Item $_.FullName ($_.Name + '.bak') -Force }

$yaml = @'
name: Build Binary
on:
  workflow_dispatch:
  push:
    branches: ["**"]
jobs:
  build:
    strategy:
      fail-fast: false
      matrix:
        config:
          - { name: Windows,   os: windows-latest }
          - { name: macOS,     os: macos-latest }
          - { name: iOS,       os: macos-latest,  target: iOS }
          - { name: Android32, os: ubuntu-latest, target: Android32 }
          - { name: Android64, os: ubuntu-latest, target: Android64 }
    name: ${{ matrix.config.name }}
    runs-on: ${{ matrix.config.os }}
    steps:
      - uses: actions/checkout@v4
      - uses: geode-sdk/build-geode-mod@main
        with:
          bindings: geode-sdk/bindings
          bindings-ref: main
          combine: true
          target: ${{ matrix.config.target }}
  package:
    name: Package builds
    runs-on: ubuntu-latest
    needs: [build]
    steps:
      - uses: geode-sdk/build-geode-mod/combine@main
        id: build
      - uses: actions/upload-artifact@v4
        with:
          name: Build Output
          path: ${{ steps.build.outputs.build-output }}
'@

$utf8 = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText((Join-Path $wfDir 'multi-platform.yml'), ($yaml -replace "`r`n", "`n"), $utf8)

git add -A
git commit -m "Build for Windows, macOS, iOS, Android32, Android64"
git push

Write-Host "`nSelesai. Cek hasil build di: https://github.com/mimiixann-bit/image-overlay/actions"
