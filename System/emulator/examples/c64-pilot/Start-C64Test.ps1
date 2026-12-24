# Requires PowerShell 7, CMake, and the Visual Studio 2022 C++ tools.
param(
    [Parameter(Mandatory)] [string] $HardwarePackageDirectory,
    [Parameter(Mandatory)] [string] $TestDirectory,
    [switch] $BuildOnly
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../../..')).Path
$hardware = [IO.Path]::TrimEndingDirectorySeparator((Resolve-Path -LiteralPath $HardwarePackageDirectory).Path)
$test = [IO.Path]::TrimEndingDirectorySeparator($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($TestDirectory))
$separator = [IO.Path]::DirectorySeparatorChar
if ((Test-Path -LiteralPath $test) -or $test.StartsWith($hardware + $separator, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a new test directory outside your hardware release folder.'
}

$required = 'goc64.aqx', 'c64.core', 'chargen.rom', 'basic.rom', 'kernal.rom'
foreach ($name in $required) {
    if (!(Test-Path -LiteralPath (Join-Path $hardware $name) -PathType Leaf)) {
        throw "The hardware folder is missing $name."
    }
}

$inputCopy = Join-Path $test 'hardware inputs'
[void] [IO.Directory]::CreateDirectory($inputCopy)
foreach ($name in $required + @('browser.bin', 'dos.bin', 'dosvec.bin')) {
    $file = Join-Path $hardware $name
    if (Test-Path -LiteralPath $file -PathType Leaf) {
        Copy-Item -LiteralPath $file -Destination $inputCopy
    }
}

$sd = Join-Path $test 'sd'
$cores = Join-Path $sd 'cores'
$package = Join-Path $cores 'C64'
& (Join-Path $PSScriptRoot 'Build-C64Package.ps1') -AquariusPlusSource $repo `
    -HardwarePackageDirectory $inputCopy -Destination $package -BuildDirectory (Join-Path $test 'plugin build')

$emulatorSource = Join-Path $repo 'System/emulator'
$build = Join-Path $test 'emulator build'
cmake -S $emulatorSource -B $build -G 'Visual Studio 17 2022' -A x64 '-DAQPLUS_MARK_TEST_BUILD=ON' '-DAQPLUS_TEST_GUEST_VERSION=V1.8'
if ($LASTEXITCODE -ne 0) { throw 'Emulator configuration failed.' }
cmake --build $build --config Release --target aqplus-emu
if ($LASTEXITCODE -ne 0) { throw 'Emulator build failed.' }

$runtime = Join-Path $build 'Release'
Copy-Item -LiteralPath (Join-Path $emulatorSource 'windows/SDL2-2.0.20/lib/x64/SDL2.dll') -Destination $runtime
if ($BuildOnly) {
    Write-Output "Built the test emulator and C64 package in $test"
    return
}

$previousProfile = $env:AQPLUS_EMU_PROFILE
$previousRoot = $env:AQPLUS_EMU_PACKAGE_ROOT
$previousLoosePlugins = $env:AQPLUS_EMU_PLUGIN_DIR
try {
    $env:AQPLUS_EMU_PROFILE = Join-Path $test 'profile'
    $env:AQPLUS_EMU_PACKAGE_ROOT = $cores
    $env:AQPLUS_EMU_PLUGIN_DIR = $null
    $commands = ('\n' * 8) + 'CD "/cores/C64"\n        RUN "goc64.aqx"\n'
    & (Join-Path $runtime 'aqplus-emu.exe') -u $sd -t $commands
    if ($LASTEXITCODE -ne 0) { throw "The test emulator exited with code $LASTEXITCODE." }
} finally {
    $env:AQPLUS_EMU_PROFILE = $previousProfile
    $env:AQPLUS_EMU_PACKAGE_ROOT = $previousRoot
    $env:AQPLUS_EMU_PLUGIN_DIR = $previousLoosePlugins
}
