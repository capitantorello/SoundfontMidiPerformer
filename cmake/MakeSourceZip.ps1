param(
    [Parameter(Mandatory = $true)][string]$Output
)

# Archivia il sorgente corrispondente a SoundfontMidiPerformer (GPLv3, sezione 6).
# Vengono inclusi solo sorgenti, script di build, documentazione, licenze e
# risorse: build/, payload.bin e i SoundFont (già nel bundle) sono esclusi.
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\', '/')
$outputDir = [System.IO.Path]::GetDirectoryName($Output)
if ($outputDir -and -not (Test-Path -LiteralPath $outputDir)) {
    New-Item -ItemType Directory -Path $outputDir -Force | Out-Null
}
if (Test-Path -LiteralPath $Output) { Remove-Item -LiteralPath $Output -Force }

$files = [System.Collections.Generic.List[string]]::new()
foreach ($name in @('CMakeLists.txt', 'README.md', 'LICENSE')) {
    $path = Join-Path $root $name
    if (-not [System.IO.File]::Exists($path)) { throw "File sorgente mancante: $path" }
    $files.Add($path)
}
foreach ($dir in @('src', 'tests', 'cmake', 'docs', 'resources', 'tools', 'third_party\QtPdf', 'assets')) {
    $full = Join-Path $root $dir
    if (-not (Test-Path -LiteralPath $full)) { continue }
    Get-ChildItem -LiteralPath $full -Recurse -File | Where-Object {
        $_.FullName -notmatch '[\\/]soundfonts[\\/]'
    } | ForEach-Object { $files.Add($_.FullName) }
}

$archive = [System.IO.Compression.ZipFile]::Open($Output, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in $files) {
        $relative = $file.Substring($root.Length).TrimStart('\', '/').Replace('\', '/')
        $entry = $archive.CreateEntry($relative, [System.IO.Compression.CompressionLevel]::Optimal)
        $entryStream = $entry.Open()
        try {
            $input = [System.IO.File]::OpenRead($file)
            try { $input.CopyTo($entryStream) } finally { $input.Dispose() }
        } finally {
            $entryStream.Dispose()
        }
    }
} finally {
    $archive.Dispose()
}

$bytes = [System.IO.FileInfo]::new($Output).Length
Write-Host "Archivio sorgente creato: $Output ($bytes byte, $($files.Count) file)"
