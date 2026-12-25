param(
    [Parameter(Mandatory)] [string] $TestDirectory,
    [Parameter(Mandatory)] [string] $WindowsX64Plugin,
    [string] $AquariusPlusSource = (Join-Path $PSScriptRoot '../../../..')
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath $AquariusPlusSource).Path
$plugin = (Resolve-Path -LiteralPath $WindowsX64Plugin).Path
$test = (New-Item -ItemType Directory -Path $TestDirectory -ErrorAction Stop).FullName
$inputs = (New-Item -ItemType Directory -Path (Join-Path $test 'local inputs')).FullName
$source = Join-Path $repo 'EndUser/sdcard/cores/aqms/goaqms.aqx'
$launcher = [IO.File]::ReadAllBytes($source)
$contents = [Text.Encoding]::ASCII.GetString($launcher)
$offset = $contents.IndexOf("aqms.core`0", [StringComparison]::Ordinal)
if ($offset -lt 0 -or $offset -ne $contents.LastIndexOf("aqms.core`0", [StringComparison]::Ordinal)) {
    throw 'Expected exactly one AQMS filename in the reference launcher.'
}
[Text.Encoding]::ASCII.GetBytes('a26d.core').CopyTo($launcher, $offset)
[IO.File]::WriteAllBytes((Join-Path $inputs 'goa26d.aqx'), $launcher)

# This marker exercises only the Windows emulator's normal core-load path.
'Emulator-only Atari 2600 joystick diagnostic marker' |
    Set-Content -LiteralPath (Join-Path $inputs 'a26d.core') -Encoding ascii
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'CONTROLS.TXT') -Destination $inputs
& (Join-Path $repo 'System/emulator/Package-Core.ps1') -SourceDirectory $inputs `
    -CoreFile 'a26d.core' -LauncherFile 'goa26d.aqx' -WindowsX64Plugin $plugin `
    -Destination (Join-Path $test 'sd/cores/2600') -DisplayName 'Atari 2600 joystick test (Windows only)' -StartInPackageDirectory
