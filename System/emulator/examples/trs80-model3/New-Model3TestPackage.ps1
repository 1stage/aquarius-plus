param(
    [Parameter(Mandatory)] [string] $TestDirectory,
    [string] $LocalRom,
    [string] $AquariusPlusSource = (Join-Path $PSScriptRoot '../../../..')
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath $AquariusPlusSource).Path
$coreId = 'm3dg'
$folder = 'model3-diagnostic'
$displayName = 'TRS-80 Model III diagnostic (Windows only)'
if ($LocalRom) {
    $rom = Get-Item -LiteralPath $LocalRom
    if ($rom.PSIsContainer -or $rom.Length -ne 14336) { throw 'Supply a 14 KiB Model III ROM image.' }
    $coreId = 'm3ba'
    $folder = 'model3-basic'
    $displayName = 'TRS-80 Model III BASIC (Windows only)'
}
$test = (New-Item -ItemType Directory -Path $TestDirectory -ErrorAction Stop).FullName
$inputs = (New-Item -ItemType Directory -Path (Join-Path $test 'local inputs')).FullName
$source = Join-Path $repo 'EndUser/sdcard/cores/aqms/goaqms.aqx'
$launcher = [IO.File]::ReadAllBytes($source)
$contents = [Text.Encoding]::ASCII.GetString($launcher)
$offset = $contents.IndexOf("aqms.core`0", [StringComparison]::Ordinal)
if ($offset -lt 0 -or $offset -ne $contents.LastIndexOf("aqms.core`0", [StringComparison]::Ordinal)) {
    throw 'Expected exactly one core filename in the reference launcher.'
}
[Text.Encoding]::ASCII.GetBytes("$coreId.core").CopyTo($launcher, $offset)
[IO.File]::WriteAllBytes((Join-Path $inputs "go$coreId.aqx"), $launcher)
if ($LocalRom) {
    Copy-Item -LiteralPath $rom.FullName -Destination (Join-Path $inputs 'model3.rom')
}

# The .core marker exists only to exercise the Windows emulator’s core selection path.
'Emulator-only TRS-80 Model III marker' | Set-Content -LiteralPath (Join-Path $inputs "$coreId.core") -Encoding ascii
& (Join-Path $repo 'System/emulator/Package-Core.ps1') -SourceDirectory $inputs `
    -CoreFile "$coreId.core" -LauncherFile "go$coreId.aqx" `
    -WindowsX64Plugin (Join-Path $PSScriptRoot "build/Release/$coreId.dll") `
    -Destination (Join-Path $test "sd/cores/$folder") -DisplayName $displayName -StartInPackageDirectory
