#!/bin/bash
# The app as it goes onto a real phone: not debuggable, made small, signed with a key made here the first time.
#   ANDROID_HOME=... android/release.sh OUT.apk
# SHELF_PHONE_KEYS (~/.local/share/shelf-dev-keys) holds the key and its password, outside git and for the owner's eyes only. Keep a copy of that
# folder: without it there is no update, only removing the app and pairing anew.
set -euo pipefail
umask 077
here=$(dirname "$(realpath "$0")")
out=$(realpath -m "${1:?where to}")
keys=$(realpath -m "${SHELF_PHONE_KEYS:-$HOME/.local/share/shelf-dev-keys}")
top=$(git -C "$here" rev-parse --show-toplevel 2>/dev/null || dirname "$here")
case "$keys/" in "$(realpath "$top")"/*) echo "the key must not lie in the source tree" >&2; exit 2;; esac
tools=$(ls -d "${ANDROID_HOME:?}"/build-tools/* | sort -V | tail -1)
mkdir -p "$keys"; chmod 700 "$keys"
if [ ! -e "$keys/shelf-phone.p12" ]; then
    [ -e "$keys/shelf-phone.pass" ] || head -c 32 /dev/urandom | base64 | tr -d '\n=+/' > "$keys/shelf-phone.pass"
    keytool -genkeypair -keystore "$keys/shelf-phone.p12" -storetype PKCS12 -storepass:file "$keys/shelf-phone.pass" -alias shelf-phone -keyalg RSA -keysize 4096 -validity 12000 -dname "CN=Shelf Phone" 2> /dev/null
    echo "made a new key in $keys"
fi
if [ -z "${SHELF_BUILT:-}" ]; then (cd "$here" && ./gradlew --no-daemon --console=plain :app:assembleRelease); fi      # SHELF_BUILT: Gradle has run already
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
"$tools/zipalign" -P 16 -f 4 "$here/app/build/outputs/apk/release/app-release-unsigned.apk" "$work/a.apk"
"$tools/apksigner" sign --ks "$keys/shelf-phone.p12" --ks-type PKCS12 --ks-key-alias shelf-phone --ks-pass "file:$keys/shelf-phone.pass" --v4-signing-enabled false --out "$work/b.apk" "$work/a.apk"
"$tools/apksigner" verify --min-sdk-version 33 --print-certs "$work/b.apk" | grep -i 'SHA-256 digest' | head -1
"$tools/aapt2" dump badging "$work/b.apk" | grep -q application-debuggable && { echo "this one is debuggable" >&2; exit 3; }
mkdir -p "$(dirname "$out")"
install -m 644 "$work/b.apk" "$out"
(cd "$(dirname "$out")" && sha256sum "$(basename "$out")" > "$(basename "$out").sha256" && chmod 644 "$(basename "$out").sha256" && ls -l "$(basename "$out")")
