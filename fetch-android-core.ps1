$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$release = Invoke-RestMethod 'https://api.github.com/repos/2dust/AndroidLibXrayLite/releases/tags/v26.11.9'
$asset = @($release.assets | Where-Object { $_.name -eq 'libv2ray.aar' })
if ($asset.Count -ne 1) { throw 'Download libv2ray.aar manually from the official release.' }
New-Item -ItemType Directory -Force android/libs | Out-Null
Invoke-WebRequest $asset[0].browser_download_url -OutFile android/libs/libv2ray.aar
$hash = (Get-FileHash android/libs/libv2ray.aar -Algorithm SHA256).Hash.ToLowerInvariant()
if ($asset[0].digest -and $asset[0].digest -ne "sha256:$hash") { Remove-Item android/libs/libv2ray.aar; throw 'SHA256 mismatch' }
Write-Host "SHA256: $hash"
