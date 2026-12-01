#!/usr/bin/env bash
set -euo pipefail
# Print the signed release-note line. The key stays outside the release.
tag=$1
package=$2
key=$3
name=$(basename "$package")
test "$name" = MCAT-Windows-x64-Setup.exe
[[ "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]
actual=$(openssl rsa -in "$key" -noout -modulus)
[[ "${actual#Modulus=}" == "${MCAT_UPDATE_MODULUS^^}" ]]
digest=$(sha256sum "$package" | cut -d' ' -f1)
signature=$(printf '%s\n%s\n%s\n' "$tag" "$name" "$digest" |
  openssl dgst -sha256 -sign "$key" | openssl base64 -A)
printf 'MCAT-RSA-SHA256: %s\n' "$signature"
