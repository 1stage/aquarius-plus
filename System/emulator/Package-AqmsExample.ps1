param(
    [Parameter(Mandatory)]
    [string] $BuildDirectory,

    [Parameter(Mandatory)]
    [string] $Destination
)

$ErrorActionPreference = 'Stop'

$source = Join-Path $PSScriptRoot '../../EndUser/sdcard/cores/aqms'
$coreSource = Join-Path $source 'aqms.core'
$launcherSource = Join-Path $source 'goaqms.aqx'
$pluginSource = Join-Path $BuildDirectory 'aqpd.dll'

foreach ($inputFile in $coreSource, $launcherSource, $pluginSource) {
    if (!(Test-Path -LiteralPath $inputFile -PathType Leaf)) {
        throw "Required AQMS sample file is missing: $inputFile"
    }
}
if (Test-Path -LiteralPath $Destination) {
    throw "Choose a new package destination: $Destination"
}

# Keep the existing AQX format. The two core filenames have equal byte lengths.
$launcher = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $launcherSource).Path)
$launcherText = [Text.Encoding]::ASCII.GetString($launcher)
$offset = $launcherText.IndexOf("aqms.core`0", [StringComparison]::Ordinal)
if ($offset -lt 0 -or $offset -ne $launcherText.LastIndexOf("aqms.core`0", [StringComparison]::Ordinal)) {
    throw 'Expected one AQMS core filename in the sample launcher.'
}
[Text.Encoding]::ASCII.GetBytes('aqpd.core').CopyTo($launcher, $offset)

$package = New-Item -ItemType Directory -Path $Destination
$pluginDir = New-Item -ItemType Directory -Path (Join-Path $package.FullName 'emulator/windows-x64') -Force
Copy-Item -LiteralPath $coreSource -Destination (Join-Path $package.FullName 'aqpd.core')
Copy-Item -LiteralPath $pluginSource -Destination (Join-Path $pluginDir.FullName 'aqpd.dll')
[IO.File]::WriteAllBytes((Join-Path $package.FullName 'goaqpd.aqx'), $launcher)
'AQMS plugin example' | Set-Content -LiteralPath (Join-Path $package.FullName 'aqpd.coreinfo') -Encoding ascii

$manifest = [ordered]@{
    schemaVersion = 1
    core = 'aqpd.core'
    launcher = 'goaqpd.aqx'
    pluginAbi = 1
    plugins = [ordered]@{
        'windows-x64' = [ordered]@{
            path = 'windows-x64/aqpd.dll'
        }
    }
}
$manifest | ConvertTo-Json -Depth 5 |
    Set-Content -LiteralPath (Join-Path $package.FullName 'emulator/plugin.json') -Encoding ascii

Get-Item -LiteralPath $package.FullName
