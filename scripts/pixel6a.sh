#!/bin/sh
# Pixel 6a Voice Input 6a Max helper.
# Usage: scripts/pixel6a.sh [build|install|compile|ime|logs|status|all]
# Override device: PIXEL6A_SERIAL=<serial> or ANDROID_SERIAL.
set -eu

SERIAL="${PIXEL6A_SERIAL:-${ANDROID_SERIAL:-29191JEGR05709}}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$ROOT/futo-voice-input"
APK="$APP/app/build/outputs/apk/fDroid/release/app-fDroid-release.apk"
PKG="org.swordintel.voiceinput.pixel6a"
IME_ID="$PKG/org.futo.voiceinput.VoiceInputMethodService"
ADB="adb"

adbx() { "$ADB" -s "$SERIAL" "$@"; }

need_device() {
    adbx get-state >/dev/null 2>&1 || { echo "Device $SERIAL not connected (adb devices)." >&2; exit 2; }
}

cmd_build() {
    cd "$APP"
    ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}" \
        ./gradlew --no-daemon --max-workers=30 :app:assembleFDroidRelease
    test -s "$APK"
    ls -la "$APK"
}

cmd_install() {
    need_device
    adbx install -r "$APK"
}

cmd_compile() {
    need_device
    adbx shell cmd package compile -m speed -f "$PKG"
}

cmd_ime() {
    need_device
    adbx shell ime enable "$IME_ID"
    adbx shell ime set "$IME_ID"
    adbx shell ime list -s
}

cmd_logs() {
    need_device
    # edgetpu telemetry + backend/fallback lines; Ctrl-C to stop.
    adbx logcat -v time | grep -E --line-buffered 'edgetpu|TRANSCRIBE|VoiceInput'
}

cmd_status() {
    need_device
    echo "== device =="
    adbx shell getprop ro.product.model
    adbx shell getprop ro.build.version.release
    echo "== package =="
    adbx shell dumpsys package "$PKG" | grep -E 'versionName|versionCode' | head -2
    echo "== models =="
    adbx shell ls -la "/sdcard/Android/data/$PKG/files/" 2>/dev/null || echo "(no external model dir)"
    echo "== edgetpu cache =="
    # Release builds deny shell access to /data/data/<pkg>; verify via
    # [edgetpu:*] cache_hits in 'scripts/pixel6a.sh logs' instead.
    adbx shell run-as "$PKG" ls code_cache/edgetpu_nnapi_cache 2>/dev/null | head -5
    adbx shell run-as "$PKG" ls code_cache/edgetpu_nnapi_cache >/dev/null 2>&1 || \
        echo "(inaccessible to shell - release build; use logs cache_hits)"
}

cmd_all() {
    cmd_build
    cmd_install
    cmd_compile
    echo
    echo "Done. Enable the keyboard with: scripts/pixel6a.sh ime"
    echo "Watch telemetry with:          scripts/pixel6a.sh logs"
}

case "${1:-all}" in
    build)   cmd_build ;;
    install) cmd_install ;;
    compile) cmd_compile ;;
    ime)     cmd_ime ;;
    logs)    cmd_logs ;;
    status)  cmd_status ;;
    all)     cmd_all ;;
    *) echo "Usage: $0 [build|install|compile|ime|logs|status|all]" >&2; exit 2 ;;
esac
