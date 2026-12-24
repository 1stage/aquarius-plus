# Requires PowerShell 7, CMake, and the Visual Studio 2022 C++ tools.
param(
    [Parameter(Mandatory)] [string] $AquariusPlusSource,
    [Parameter(Mandatory)] [string] $HardwarePackageDirectory,
    [Parameter(Mandatory)] [string] $Destination,
    [string] $BuildDirectory = (Join-Path $PSScriptRoot 'build-windows-x64')
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath $AquariusPlusSource).Path
$inputs = [IO.Path]::TrimEndingDirectorySeparator((Resolve-Path -LiteralPath $HardwarePackageDirectory).Path)
$build = [IO.Path]::TrimEndingDirectorySeparator($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDirectory))
$target = [IO.Path]::TrimEndingDirectorySeparator($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination))
$separator = [IO.Path]::DirectorySeparatorChar
$comparison = [StringComparison]::OrdinalIgnoreCase
if ((Test-Path -LiteralPath $target) -or $target.StartsWith($inputs + $separator, $comparison) -or $target -ieq $inputs) {
    throw 'Choose a new package destination outside the hardware input directory.'
}
if ($build -ieq $inputs -or $build.StartsWith($inputs + $separator, $comparison) -or
    $build -ieq $target -or $build.StartsWith($target + $separator, $comparison)) {
    throw 'Choose a build directory outside the hardware input and package destination.'
}

foreach ($name in 'goc64.aqx','c64.core') {
    if (!(Test-Path -LiteralPath (Join-Path $inputs $name) -PathType Leaf)) {
        throw "Hardware package input is missing $name."
    }
}
foreach ($rom in @{ Name = 'chargen.rom'; Size = 4096 }, @{ Name = 'basic.rom'; Size = 8192 }, @{ Name = 'kernal.rom'; Size = 8192 }) {
    $file = Get-Item -LiteralPath (Join-Path $inputs $rom.Name)
    if ($file.PSIsContainer -or $file.Length -ne $rom.Size) {
        throw "$($rom.Name) must contain $($rom.Size) bytes."
    }
}

cmake -S $PSScriptRoot -B $build -G 'Visual Studio 17 2022' -A x64 "-DAQPLUS_SOURCE_DIR:PATH=$repo"
if ($LASTEXITCODE -ne 0) { throw 'C64 configuration failed.' }
cmake --build $build --config Release --target c64
if ($LASTEXITCODE -ne 0) { throw 'C64 build failed.' }

$packager = Join-Path $repo 'System/emulator/Package-Core.ps1'
& $packager -SourceDirectory $inputs -CoreFile 'c64.core' -LauncherFile 'goc64.aqx' `
    -WindowsX64Plugin (Join-Path $build 'Release/c64.dll') -Destination $target `
    -DisplayName 'C64 Windows pilot' -StartInPackageDirectory
