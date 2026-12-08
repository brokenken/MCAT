$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
# Match the version and checksum in vcpkg-ports/mcat-android-core.
$version = '26.12.2'
$expectedSha512 = 'efc2796bcc28091388dd05769270f096bea3deb9ba1ee22b5d46382922f88e1c60b0cd0b50e4736b3c0edbfc80e52b6ac5db21ff835c4479df2ba2f21ac964f6'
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
