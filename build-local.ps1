# Jalankan dari D:\image-overlay:  powershell -ExecutionPolicy Bypass -File .\build-local.ps1
$ErrorActionPreference = 'Stop'

if (-not (Test-Path .\mod.json)) { throw "Jalankan dari root project (D:\image-overlay)." }
if (-not $env:GEODE_SDK) { $env:GEODE_SDK = 'D:\GeodeSDK' }
if (-not $env:ANDROID_NDK_ROOT) { $env:ANDROID_NDK_ROOT = 'D:\Android\android-ndk-r27c' }
if (-not (Test-Path "$env:ANDROID_NDK_ROOT\ndk-build.cmd")) { throw "NDK tidak ditemukan di $env:ANDROID_NDK_ROOT" }
$env:ANDROID_NDK_HOME = $env:ANDROID_NDK_ROOT

# --- Cari / install vcpkg ---
$vcpkgRoot = $null
foreach ($c in @($env:VCPKG_ROOT, 'D:\vcpkg', 'C:\vcpkg', "$env:USERPROFILE\vcpkg")) {
    if ($c -and (Test-Path "$c\vcpkg.exe")) { $vcpkgRoot = $c; break }
}
if (-not $vcpkgRoot) {
    $cmd = Get-Command vcpkg -ErrorAction SilentlyContinue
    if ($cmd) { $vcpkgRoot = Split-Path $cmd.Source }
}
if (-not $vcpkgRoot) {
    Write-Host "vcpkg tidak ada, clone ke D:\vcpkg ..." -ForegroundColor Yellow
    git clone https://github.com/microsoft/vcpkg D:\vcpkg
    & D:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
    $vcpkgRoot = 'D:\vcpkg'
}
$vcpkg = Join-Path $vcpkgRoot 'vcpkg.exe'
Write-Host "vcpkg: $vcpkgRoot"

$out = Join-Path (Get-Location) 'out'
New-Item -ItemType Directory -Force $out | Out-Null

function Install-Ffmpeg($triplet) {
    $marker = Join-Path $vcpkgRoot "installed\$triplet\share\ffmpeg"
    if (Test-Path $marker) { Write-Host "FFmpeg $triplet sudah ada." ; return }
    Write-Host "`n=== Install FFmpeg $triplet (lama, 15-40 menit) ===" -ForegroundColor Cyan
    Push-Location $vcpkgRoot   # keluar dari folder project supaya vcpkg.json (manifest mode) tidak terbaca
    try {
        & $vcpkg install "ffmpeg[core,avcodec,avformat,swscale]:$triplet" --recurse
        if ($LASTEXITCODE -ne 0) { throw "Install FFmpeg $triplet gagal." }
    } finally { Pop-Location }
}

function Build-Platform($name, $platformArg, $triplet) {
    $dest = Join-Path $out "$name.geode"
    if ($name -eq 'windows' -and (Test-Path $dest)) { Write-Host "windows.geode sudah ada, dilewati."; return $dest }
    Write-Host "`n=== Build $name ===" -ForegroundColor Cyan
    $oldPrefix = $env:CMAKE_PREFIX_PATH
    if ($triplet) {
        Install-Ffmpeg $triplet
        $env:CMAKE_PREFIX_PATH = Join-Path $vcpkgRoot "installed\$triplet"
        $bd = "build-$platformArg"
        if (Test-Path $bd) { Remove-Item $bd -Recurse -Force }
    }
    $start = Get-Date
    try {
        if ($platformArg) { geode build -p $platformArg } else { geode build }
        if ($LASTEXITCODE -ne 0) { throw "Build $name gagal." }
    } finally { $env:CMAKE_PREFIX_PATH = $oldPrefix }
    $f = Get-ChildItem -Recurse -Filter *.geode -File |
         Where-Object { $_.FullName -notlike "$out*" -and $_.LastWriteTime -ge $start } |
         Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $f) { throw "File .geode untuk $name tidak ditemukan." }
    Copy-Item $f.FullName $dest -Force
    return $dest
}

$win = Build-Platform 'windows'   $null        $null
$a64 = Build-Platform 'android64' 'android64'  'arm64-android'
$a32 = Build-Platform 'android32' 'android32'  'arm-neon-android'

Write-Host "`n=== Gabungkan ===" -ForegroundColor Cyan
geode package merge $win $a64 $a32
if ($LASTEXITCODE -ne 0) { throw "Merge gagal." }

Write-Host "`nSelesai. Hasil ada di: $out" -ForegroundColor Green
