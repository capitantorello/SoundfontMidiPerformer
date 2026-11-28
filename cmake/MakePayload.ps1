param(
    [Parameter(Mandatory = $true)][string]$Stage,
    [Parameter(Mandatory = $true)][string]$Payload,
    [Parameter(Mandatory = $true)][string]$SoundFontDir,
    [Parameter(Mandatory = $true)][string]$LicenseDir,
    [Parameter(Mandatory = $true)][string]$ProjectLicense,
    [Parameter(Mandatory = $true)][string]$SourceZip
)

# Formato payload: sequenza di record
#   int32  lunghezza byte del nome (UTF-8)
#   byte[] nome relativo (con '/' come separatore)
#   int32  lunghezza byte del file
#   byte[] contenuto del file
# Il payload viene scritto in streaming per non allocare in memoria i SoundFont grandi.
$stream = [System.IO.FileStream]::new($Payload, [System.IO.FileMode]::Create,
                                      [System.IO.FileAccess]::Write)
$writer = [System.IO.BinaryWriter]::new($stream)

function Add-PayloadEntry([string]$name, [string]$path) {
    if (-not [System.IO.File]::Exists($path)) { throw "File payload mancante: $path" }
    $nameBytes = [System.Text.Encoding]::UTF8.GetBytes($name)
    $info = [System.IO.FileInfo]::new($path)
    if ($info.Length -gt [int]::MaxValue) { throw "File payload troppo grande: $path" }
    $writer.Write([int]$nameBytes.Length)
    $writer.Write($nameBytes)
    $writer.Write([int]$info.Length)
    $input = [System.IO.File]::OpenRead($path)
    try {
        $input.CopyTo($writer.BaseStream, 1 -shl 20)
    } finally {
        $input.Dispose()
    }
}

try {
    $root = [System.IO.Path]::GetFullPath($Stage).TrimEnd('\', '/')
    $skipNames = @('test_core.exe', 'test_audio_apis.exe', 'test_midi.exe', 'SoundfontMidiPerformer.exe')
    $skipExtensions = @('.lib', '.exp', '.pdb', '.ilk')
    $files = Get-ChildItem -LiteralPath $root -Recurse -File | Sort-Object -Property FullName
    foreach ($file in $files) {
        if ($skipNames -contains $file.Name) { continue }
        if ($skipExtensions -contains $file.Extension.ToLowerInvariant()) { continue }
        $relative = $file.FullName.Substring($root.Length).TrimStart('\', '/').Replace('\', '/')
        Add-PayloadEntry $relative $file.FullName
    }

    $fontDir = [System.IO.Path]::GetFullPath($SoundFontDir).TrimEnd('\', '/')
    $fonts = Get-ChildItem -LiteralPath $fontDir -File | Sort-Object -Property Name
    foreach ($font in $fonts) {
        Add-PayloadEntry ('soundfonts/' + $font.Name) $font.FullName
    }

    $licenseDir = [System.IO.Path]::GetFullPath($LicenseDir).TrimEnd('\', '/')
    $licenses = Get-ChildItem -LiteralPath $licenseDir -File | Sort-Object -Property Name
    foreach ($license in $licenses) {
        Add-PayloadEntry ('licenses/' + $license.Name) $license.FullName
    }

    Add-PayloadEntry 'licenses/SoundfontMidiPerformer-GPLv3.txt' $ProjectLicense
    Add-PayloadEntry 'source/SoundfontMidiPerformer-src.zip' $SourceZip
} finally {
    $writer.Dispose()
    $stream.Dispose()
}

$bytes = [System.IO.FileInfo]::new($Payload).Length
Write-Host "Payload creato: $Payload ($bytes byte)"
