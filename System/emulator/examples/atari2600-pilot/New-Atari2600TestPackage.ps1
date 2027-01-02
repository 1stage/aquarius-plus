param(
    [Parameter(Mandatory)] [string] $TestDirectory,
    [Parameter(Mandatory)] [string] $WindowsX64Plugin,
    [string] $AquariusPlusSource = (Join-Path $PSScriptRoot '../../../..'),
    [string] $HardwareCore
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath $AquariusPlusSource).Path
$plugin = (Resolve-Path -LiteralPath $WindowsX64Plugin).Path
$python = (Get-Command python -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$bitstream = $null
if ($HardwareCore) {
    $bitstream = (Resolve-Path -LiteralPath $HardwareCore).Path
    $bytes = [IO.File]::ReadAllBytes($bitstream)
    if ($bytes.Length -lt 100000 -or
        ![Text.Encoding]::ASCII.GetString($bytes, 0, 256).Contains("6slx9tqg144`0")) {
        throw 'Use the Atari 2600 bitstream for the Aquarius+ XC6SLX9 TQG144 FPGA.'
    }
}
$test = (New-Item -ItemType Directory -Path $TestDirectory -ErrorAction Stop).FullName
$inputs = (New-Item -ItemType Directory -Path (Join-Path $test 'local inputs')).FullName
$source = Join-Path $repo 'EndUser/sdcard/cores/aqms/goaqms.aqx'
$launcher = [IO.File]::ReadAllBytes($source)
$contents = [Text.Encoding]::ASCII.GetString($launcher)
$offset = $contents.IndexOf("aqms.core`0", [StringComparison]::Ordinal)
if ($offset -lt 0 -or $offset -ne $contents.LastIndexOf("aqms.core`0", [StringComparison]::Ordinal)) {
    throw 'Expected exactly one AQMS filename in the reference launcher.'
}
[Text.Encoding]::ASCII.GetBytes('2600.core').CopyTo($launcher, $offset)
[IO.File]::WriteAllBytes((Join-Path $inputs 'go2600.aqx'), $launcher)

$core = Join-Path $inputs '2600.core'
if ($bitstream) {
    Copy-Item -LiteralPath $bitstream -Destination $core
} else {
    # The emulator resolves a Windows plug-in through the package manifest.
    'Emulator-only Atari 2600 marker' | Set-Content -LiteralPath $core -Encoding ascii
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'CONTROLS.TXT') -Destination $inputs
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'TIA_AUDIO_LICENSE.txt') -Destination $inputs

$roms = (New-Item -ItemType Directory -Path (Join-Path $inputs 'roms')).FullName
$diagnostics = [ordered]@{
    'TIA Audio Check.a26' = 'MakeTiaAudioCheckCart.py'
    'Joystick Ports Check.a26' = 'MakeJoystickPortsCheckCart.py'
    'Playfield Timing Check.a26' = 'MakeRasterCheckCart.py'
}
foreach ($diagnostic in $diagnostics.GetEnumerator()) {
    & $python -B (Join-Path $PSScriptRoot $diagnostic.Value) (Join-Path $roms $diagnostic.Key)
    if ($LASTEXITCODE -ne 0) {
        throw "Could not build $($diagnostic.Key)."
    }
}
& $python -B (Join-Path $PSScriptRoot 'MakeColorTestCarts.py') $roms
if ($LASTEXITCODE -ne 0) {
    throw 'Could not build the NTSC and PAL color test cartridges.'
}

& (Join-Path $repo 'System/emulator/Package-Core.ps1') -SourceDirectory $inputs `
    -CoreFile '2600.core' -LauncherFile 'go2600.aqx' -WindowsX64Plugin $plugin `
    -Destination (Join-Path $test 'sd/cores/2600') -DisplayName 'Atari 2600' -StartInPackageDirectory
