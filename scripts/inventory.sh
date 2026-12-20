#!/bin/sh
# Read-only; allow-listed metadata only. Run in Termux or with adb shell.
set -u
for key in ro.product.model ro.product.device ro.board.platform ro.soc.manufacturer ro.soc.model ro.build.version.release ro.build.version.sdk ro.build.version.security_patch ro.product.cpu.abilist; do
    v=$(getprop "$key" 2>/dev/null) || v=''
    printf '%s: %s\n' "$key" "${v:-unavailable}"
done
printf 'Kernel: '; uname -r
grep -E '^(MemTotal|MemAvailable):' /proc/meminfo 2>/dev/null || :
printf '\nCPU count, part IDs and SIMD flags (kernel view):\n'
grep -Ei '^(processor|CPU implementer|CPU part|Features)[[:space:]]*:' /proc/cpuinfo 2>/dev/null | sort | uniq -c || :
printf '\nGraphics and other declared features (not a dispatch test):\n'
pm list features 2>/dev/null | grep -E 'vulkan|opengles|usb.host|bluetooth_le|wifi.rtt|nfc|strongbox' || :
printf '\nData storage:\n'
df -h /data 2>/dev/null || :
printf '\nNo serial, Android ID, build fingerprint, IP, IMEI or account data requested.\n'
