#!/bin/sh
# Optional diagnostics in an authorized ADB shell. Read-only, filtered output.
set -u
printf 'TPU / neural-network-related Binder entries (visibility is not permission):\n'
service list 2>/dev/null | grep -Ei 'edgetpu|darwinn|android\.hardware\.neuralnetworks|neuralnetworks' || :
printf '\nTPU / neural-network-related HIDL entries (may be absent on AIDL builds):\n'
lshal 2>/dev/null | grep -Ei 'edgetpu|darwinn|android\.hardware\.neuralnetworks' || :
printf '\nAdvertised Perfetto source names (not measurements):\n'
perfetto --query 2>/dev/null | grep -Ei 'android\.power|linux\.ftrace|edgetpu|darwinn' || :
