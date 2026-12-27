# Requires PowerShell 7. The approval certificate and its private key stay outside the package.
[CmdletBinding(DefaultParameterSetName = 'Pfx')]
param(
    [Parameter(Mandatory)]
    [string] $PackageDirectory,

    [Parameter(Mandatory, ParameterSetName = 'Pfx')]
    [string] $SigningCertificatePath,

    [Parameter(Mandatory, ParameterSetName = 'Pfx')]
    [securestring] $SigningCertificatePassword,

    [Parameter(Mandatory, ParameterSetName = 'WindowsStore')]
    [ValidatePattern('^[a-fA-F0-9]{40}$')]
    [string] $SigningCertificateThumbprint
)

$ErrorActionPreference = 'Stop'
$package = (Resolve-Path -LiteralPath $PackageDirectory).Path
$emulatorDirectory = Join-Path $package 'emulator'
$manifestPath = Join-Path $emulatorDirectory 'plugin.json'
$signaturePath = Join-Path $emulatorDirectory 'plugin.sig'
foreach ($path in $package, $emulatorDirectory, $manifestPath, $signaturePath) {
    if ((Test-Path -LiteralPath $path) -and
        ((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Approval requires ordinary package files and directories: $path"
    }
}
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json -AsHashtable
if ($manifest.schemaVersion -ne 1 -or $manifest.plugins.Count -eq 0) {
    throw 'Expected a version 1 core package manifest with at least one plugin.'
}

function Get-PackageHash([string] $directory, [string] $path) {
    $parts = $path -split '[\\/]'
    foreach ($part in $parts) {
        if ($part -notmatch '^[a-zA-Z0-9_.-]+$' -or $part.EndsWith('.')) {
            throw "Invalid relative package path: $path"
        }
        $directory = Join-Path $directory $part
        $entry = Get-Item -LiteralPath $directory
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Package paths must refer to regular files and directories: $path"
        }
    }
    if ($entry.PSIsContainer) {
        throw "Expected a regular file: $path"
    }
    return (Get-FileHash -LiteralPath $entry.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
}

if ($manifest.core -notmatch '^[^\\/:]+\.core$' -or $manifest.launcher -notmatch '^[^\\/:]+\.aqx$') {
    throw 'The core and launcher must be filenames at the package root.'
}
$manifest.coreSha256 = Get-PackageHash $package $manifest.core
$manifest.launcherSha256 = Get-PackageHash $package $manifest.launcher
foreach ($plugin in $manifest.plugins.Values) {
    $plugin.sha256 = Get-PackageHash $package ('emulator/' + $plugin.path)
}

if ($PSCmdlet.ParameterSetName -eq 'WindowsStore') {
    $certificate = Get-Item -LiteralPath "Cert:\CurrentUser\My\$SigningCertificateThumbprint"
} else {
    $certificateFile = (Resolve-Path -LiteralPath $SigningCertificatePath).Path
    $certificate = [Security.Cryptography.X509Certificates.X509Certificate2]::new(
        $certificateFile, $SigningCertificatePassword,
        [Security.Cryptography.X509Certificates.X509KeyStorageFlags]::EphemeralKeySet)
}
try {
    $key = [Security.Cryptography.X509Certificates.RSACertificateExtensions]::GetRSAPrivateKey($certificate)
    if (!$key) {
        throw 'The signing certificate must contain an RSA private key.'
    }
    try {
        if ($key.KeySize -lt 3072) {
            throw 'Use a package approval key with at least 3072 RSA bits.'
        }
        $bytes = [Text.Encoding]::UTF8.GetBytes(($manifest | ConvertTo-Json -Depth 12) + "`n")
        $signature = $key.SignData($bytes, [Security.Cryptography.HashAlgorithmName]::SHA256,
            [Security.Cryptography.RSASignaturePadding]::Pkcs1)
        [IO.File]::WriteAllBytes($manifestPath, $bytes)
        [IO.File]::WriteAllBytes($signaturePath, $signature)
    } finally {
        $key.Dispose()
    }
} finally {
    $certificate.Dispose()
}
