#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cc -std=c11 -O2 -Wall -Wextra -Werror native/probe.c -ldl -o "$tmp/probe"
# Intentional incomplete library validates readable missing-symbol handling,
# independent of what is installed on the host.
printf 'int dummy(void) { return 1; }\n' > "$tmp/fake.c"
cc -shared -fPIC "$tmp/fake.c" -o "$tmp/libneuralnetworks.so"
rc=0
LD_LIBRARY_PATH="$tmp" "$tmp/probe" > "$tmp/report" || rc=$?
test "$rc" = 2
grep -F 'Missing NNAPI entry point: ANeuralNetworks_getDeviceCount' "$tmp/report"
cc -std=c11 -Wall -Wextra -Werror -shared -fPIC tests/fake_nnapi.c -o "$tmp/libneuralnetworks.so"
LD_LIBRARY_PATH="$tmp" "$tmp/probe" > "$tmp/report"
grep -F 'QUANT8 ADD: PASS [134, 138, 142, 146]' "$tmp/report"
grep -F 'FP32 ADD output: 3 5 7 9 (PASS)' "$tmp/report"
grep -F 'FP32 FULLY_CONNECTED output: 31 19 (PASS)' "$tmp/report"
grep -F 'Accelerator-class devices passing at least one exclusive test: 1' "$tmp/report"
grep -F 'Driver-reported ON_HARDWARE: 123 ns.' "$tmp/report"
sh -n scripts/inventory.sh
printf 'Host smoke passed (no device or vendor-driver validation).\n'
