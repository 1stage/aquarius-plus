# Requires PowerShell 7.
param(
    [Parameter(Mandatory)]
    [string] $SourceDirectory,

    [Parameter(Mandatory)]
    [ValidatePattern('^[A-Za-z0-9_.-]+\.core$')]
    [string] $CoreFile,

    [Parameter(Mandatory)]
    [ValidatePattern('^[A-Za-z0-9_.-]+\.aqx$')]
    [string] $LauncherFile,

    [Parameter(Mandatory)]
    [string] $WindowsX64Plugin,

    [Parameter(Mandatory)]
    [string] $Destination,

    [ValidateRange(1, 2147483647)]
    [int] $PluginAbi = 1,

    [ValidatePattern('^[ -~]{1,127}$')]
    [string] $DisplayName,

    [switch] $StartInPackageDirectory
)

$ErrorActionPreference = 'Stop'
$source = Get-Item -LiteralPath $SourceDirectory
$plugin = Get-Item -LiteralPath $WindowsX64Plugin
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
$target = [IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetFullPath($target))
$sourcePath = [IO.Path]::TrimEndingDirectorySeparator($source.FullName)

if (!$source.PSIsContainer -or ($source.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'SourceDirectory must be an ordinary directory.'
}
if ($plugin.PSIsContainer -or $plugin.Extension -ne '.dll' -or
    ($plugin.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'WindowsX64Plugin must be a regular DLL file.'
}

$reader = [IO.BinaryReader]::new([IO.File]::OpenRead($plugin.FullName))
try {
    if ($reader.BaseStream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5a4d) {
        throw 'The plugin is not a Windows PE file.'
    }
    $reader.BaseStream.Position = 60
    $peOffset = $reader.ReadUInt32()
    if ($peOffset -lt 64 -or $peOffset -gt ($reader.BaseStream.Length - 24)) {
        throw 'The plugin has an invalid PE header.'
    }
    $reader.BaseStream.Position = $peOffset
    if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
        throw 'The plugin must target Windows x64.'
    }
    $reader.BaseStream.Position = [long]$peOffset + 22
    if (!($reader.ReadUInt16() -band 0x2000)) {
        throw 'The plugin PE file must be a DLL.'
    }
} finally {
    $reader.Dispose()
}
if ((Test-Path -LiteralPath $target) -or
    $target.StartsWith($sourcePath + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a new destination outside the source directory.'
}
if (Test-Path -LiteralPath (Join-Path $sourcePath 'emulator')) {
    throw 'The source directory must contain the hardware and shared files. The script creates the emulator subfolder.'
}

foreach ($required in $CoreFile, $LauncherFile) {
    if (!(Test-Path -LiteralPath (Join-Path $sourcePath $required) -PathType Leaf)) {
        throw "Required file missing from the source directory: $required"
    }
}
$sourceEntries = @(Get-ChildItem -LiteralPath $sourcePath -Force)
$reparsePoint = Get-ChildItem -LiteralPath $sourcePath -Recurse -Force |
    Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } |
    Select-Object -First 1
if ($reparsePoint) {
    throw "Package source must not contain symlinks or junctions: $($reparsePoint.Name)"
}

$parent = [IO.Path]::GetDirectoryName($target)
[IO.Directory]::CreateDirectory($parent) | Out-Null
$staging = Join-Path $parent ('.aqplus-package-' + [Guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($staging) | Out-Null

try {
    foreach ($entry in $sourceEntries) {
        Copy-Item -LiteralPath $entry.FullName -Destination $staging -Recurse
    }
    $emulatorDirectory = Join-Path $staging 'emulator'
    $platformDirectory = Join-Path $emulatorDirectory 'windows-x64'
    [IO.Directory]::CreateDirectory($platformDirectory) | Out-Null

    $coreName = $CoreFile.ToLowerInvariant()
    $pluginName = [IO.Path]::GetFileNameWithoutExtension($coreName) + '.dll'
    Copy-Item -LiteralPath $plugin.FullName -Destination (Join-Path $platformDirectory $pluginName)
    if ($DisplayName) {
        $DisplayName | Set-Content -LiteralPath (Join-Path $staging ($CoreFile + 'info')) -Encoding ascii -NoNewline
    }

    $manifest = [ordered]@{
        schemaVersion = 1
        core = $coreName
        launcher = $LauncherFile
        pluginAbi = $PluginAbi
        plugins = [ordered]@{
            'windows-x64' = [ordered]@{ path = "windows-x64/$pluginName" }
        }
    }
    if ($StartInPackageDirectory) {
        $manifest.plugins['windows-x64']['sdWorkingDirectory'] = 'package'
    }
    $manifest | ConvertTo-Json -Depth 5 |
        Set-Content -LiteralPath (Join-Path $emulatorDirectory 'plugin.json') -Encoding ascii

    [IO.Directory]::Move($staging, $target)
} finally {
    if (Test-Path -LiteralPath $staging) {
        $resolvedStaging = (Resolve-Path -LiteralPath $staging).Path
        if ($resolvedStaging -eq $staging -and [IO.Path]::GetDirectoryName($resolvedStaging) -eq $parent) {
            Remove-Item -LiteralPath $resolvedStaging -Recurse -Force
        }
    }
}

Get-Item -LiteralPath $target
