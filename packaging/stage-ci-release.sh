#!/usr/bin/env bash
# Stage only release artifacts produced by a successful push CI for this commit.
set -euo pipefail

rebuild() {
  printf 'Release artifact reuse skipped: %s\n' "$1"
  exit 0
}

sha=$(git rev-parse --verify 'HEAD^{commit}')
[[ "$sha" =~ ^[0-9a-f]{40}$ ]] || rebuild 'could not resolve the tag commit'
[[ "${MCAT_UPDATE_MODULUS:-}" =~ ^[0-9A-Fa-f]{768}$ ]] || rebuild 'update modulus is unavailable or invalid'
windows_key=$(printf '%s' "${MCAT_UPDATE_MODULUS^^}" | sha256sum | cut -d' ' -f1)

runs=$(gh api --method GET "repos/$GITHUB_REPOSITORY/actions/workflows/ci.yml/runs" \
  -f branch=main -f event=push -f status=success -f head_sha="$sha" -F per_page=10) \
  || rebuild 'GitHub could not list matching runs'
ids=$(jq -er --arg sha "$sha" --arg repo "$GITHUB_REPOSITORY" '
  .workflow_runs | map(select(
    .head_sha == $sha and .head_branch == "main" and
    .event == "push" and .status == "completed" and .conclusion == "success" and
    .path == ".github/workflows/ci.yml" and .head_repository.full_name == $repo
  ) | .id | tostring | select(test("^[0-9]+$"))) | .[:5][]
' <<< "$runs") || rebuild 'no successful main push CI for this commit'

umask 077
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
[[ -n "${APK_KEYSTORE_B64:-}" && -n "${APK_STORE_PASS:-}" && -n "${APK_KEY_ALIAS:-}" ]] \
  || rebuild 'Android signer settings are unavailable'
printf '%s' "$APK_KEYSTORE_B64" | base64 --decode > "$tmp/keystore" \
  || rebuild 'Android keystore could not be decoded'
unset APK_KEYSTORE_B64
keytool -exportcert -storepass:env APK_STORE_PASS -alias "$APK_KEY_ALIAS" \
  -keystore "$tmp/keystore" -file "$tmp/certificate.der" >/dev/null 2>&1 \
  || rebuild 'current Android signer certificate could not be read'
rm -f -- "$tmp/keystore"
unset APK_STORE_PASS APK_KEY_ALIAS
android_cert=$(sha256sum "$tmp/certificate.der" | cut -d' ' -f1)

matches_hash() {
  local file=$1 expected=$2 actual
  [[ -s "$file" && "$expected" =~ ^[0-9a-f]{64}$ ]] || return 1
  actual=$(sha256sum "$file" | cut -d' ' -f1) || return 1
  [[ "$actual" == "$expected" ]]
}

while IFS= read -r run; do
  candidate=$(mktemp -d "$tmp/candidate.XXXXXXXX")
  meta=$candidate/meta
  input=$candidate/input
  # Download only the two small metadata files before attempting the binaries.
  if ! gh run download "$run" --repo "$GITHUB_REPOSITORY" --dir "$meta" \
      --name MCAT-Windows-Build-Info --name MCAT-Android-Build-Info; then
    echo "CI run $run: missing or expired build metadata."
    continue
  fi
  win=$meta/MCAT-Windows-Build-Info/windows-build.json
  apk=$meta/MCAT-Android-Build-Info/android-build.json
  if ! jq -e --arg sha "$sha" --arg key "$windows_key" \
      '.schema == 1 and .commit == $sha and .updateModulusSha256 == $key' "$win" >/dev/null ||
     ! jq -e --arg sha "$sha" --arg signer "$android_cert" \
      '.schema == 1 and .commit == $sha and .signerSha256 == $signer' "$apk" >/dev/null; then
    echo "CI run $run: commit metadata or the signing configuration does not match."
    continue
  fi
  if ! gh run download "$run" --repo "$GITHUB_REPOSITORY" --dir "$input/package/MCAT" --name MCAT-Windows ||
     ! gh run download "$run" --repo "$GITHUB_REPOSITORY" --dir "$input/assets" --name MCAT-Setup ||
     ! gh run download "$run" --repo "$GITHUB_REPOSITORY" --dir "$input/assets" --name MCAT-Signed-APK; then
    echo "CI run $run: at least one release artifact is unavailable."
    continue
  fi
  if ! matches_hash "$input/package/MCAT/bin/MCAT.exe" "$(jq -r '.exeSha256' "$win")" ||
     ! matches_hash "$input/assets/MCAT-Windows-x64-Setup.exe" "$(jq -r '.installerSha256' "$win")" ||
     ! matches_hash "$input/assets/MCAT-Android-arm64.apk" "$(jq -r '.apkSha256' "$apk")"; then
    echo "CI run $run: release file SHA-256 verification failed."
    continue
  fi

  [[ ! -e release-stage ]] || rebuild 'the staging directory already exists'
  mv -- "$input" release-stage
  printf 'ready=true\nstage_name=MCAT-Release-Staged-%s\n' "$GITHUB_RUN_ATTEMPT" >> "$GITHUB_OUTPUT"
  printf 'Reusing release artifacts from successful main CI run %s.\n' "$run"
  exit 0
done <<< "$ids"

rebuild 'none of the matching CI runs has verified, usable artifacts'
