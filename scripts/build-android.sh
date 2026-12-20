#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
command -v gradle >/dev/null || { echo 'Install Gradle 8.13 and JDK 17 first.' >&2; exit 2; }
gradle --no-daemon :app:assembleDebug
test -s app/build/outputs/apk/debug/app-debug.apk
