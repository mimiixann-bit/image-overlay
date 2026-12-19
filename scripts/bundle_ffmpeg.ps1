param(
    [Parameter(Mandatory = $true)]
    [string]$Package,
    [Parameter(Mandatory = $true)]
    [string]$FfmpegBin
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$archive = [System.IO.Compression.ZipFile]::Open(
    (Resolve-Path -LiteralPath $Package).Path,
    [System.IO.Compression.ZipArchiveMode]::Update
)

try {
    foreach ($pattern in @("avcodec-*.dll", "avformat-*.dll", "avutil-*.dll", "swscale-*.dll")) {
        $dlls = @(Get-ChildItem -LiteralPath $FfmpegBin -Filter $pattern -File)
        if ($dlls.Count -eq 0) {
            throw "Could not find FFmpeg runtime DLL matching $pattern in $FfmpegBin"
        }

        foreach ($dll in $dlls) {
            $entryName = "binaries/win/$($dll.Name)"
            $existing = $archive.GetEntry($entryName)
            if ($existing) {
                $existing.Delete()
            }
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive,
                $dll.FullName,
                $entryName,
                [System.IO.Compression.CompressionLevel]::Optimal
            ) | Out-Null
        }
    }
}
finally {
    $archive.Dispose()
}
