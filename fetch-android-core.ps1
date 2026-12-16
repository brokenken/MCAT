$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
# Match the version and checksum in vcpkg-ports/mcat-android-core.
$version = '26.12.11'
$expectedSha512 = '5e6b7e0a24341d3a3fa969db2667229abcb946171172964f4dcc02725cb13668120cb33480123ac1302c398b0ded52cc5943d8200a2c81016a0b7c4099a6f981'
$url = "https://github.com/2dust/AndroidLibXrayLite/releases/download/v$version/libv2ray.aar"
$destination = Join-Path $PSScriptRoot 'android/libs'
New-Item -ItemType Directory -Force $destination | Out-Null
$staged = Join-Path $destination ("libv2ray." + [Guid]::NewGuid().ToString('N') + '.tmp')
try {
    Invoke-WebRequest $url -OutFile $staged
    $hash = (Get-FileHash -LiteralPath $staged -Algorithm SHA512).Hash.ToLowerInvariant()
    if ($hash -cne $expectedSha512) { throw 'AndroidLibXrayLite SHA512 mismatch' }
    Move-Item -LiteralPath $staged -Destination (Join-Path $destination 'libv2ray.aar') -Force
    Write-Host "SHA512: $hash"
} finally {
    Remove-Item -LiteralPath $staged -Force -ErrorAction SilentlyContinue
}
