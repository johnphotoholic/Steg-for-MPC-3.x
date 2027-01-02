#!/usr/bin/env bash
# Runs the tests on this computer, against a simulated MPC. Run build.sh first.
#   bash tests/run.sh <folder of the MPC Plugin SDK>
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
[ $# -eq 1 ] && [ -f "$1/framework/mpc_plugin.h" ] || { sed -n '2,3p' "$0"; exit 1; }
SDK=$(cd "$1" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cd "$SDK"
gcc -shared -fPIC "$HERE/../Steg/tests/fake_alsa.c" -o /tmp/libfakeasound.so
g++ -std=c++17 -w -Iframework -I"$HERE/../Steg/src" "$HERE/../Steg/tests/test_steps.cpp" -pthread -lz -ldl -o "$T/steps"
ulimit -s 262144   # the test keeps many plugins on the stack
g++ -std=c++17 "$HERE/../Steg/tests/test_beats.cpp" -o "$T/beats"
bad=0
g++ -std=c++17 -I"$HERE/../Steg/src" "$HERE/../Steg/tests/test_padlights.cpp" -o "$T/padlights"
"$T/padlights" || bad=1
"$T/beats" || bad=1
for part in timing midi song lfo steps layout new rec sounds beats mixer undo live pads loop auto; do "$T/steps" $part || bad=1; done
# Steg and Steg Send together, as build.sh made them for this computer
g++ -std=c++17 -w -Iframework "$HERE/../Steg Send/tests/both_plugins.cpp" -pthread -ldl -o "$T/both"
"$T/both" plugins/Steg/build/native/steg.so "plugins/Steg Send/build/native/steg-send.so" "$HERE/../Steg/tests/state-0.2.0.bin" || bad=1
[ $bad = 0 ] && echo "All tests passed" || { echo "SOME TESTS FAILED"; exit 1; }
