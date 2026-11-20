#!/bin/sh
# Builds and runs the host tests for the tilt and pedal logic.
set -e
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/toe_pedal_test"
cc -std=c11 -O1 -Wall -Wextra -Werror -I../../src -o "$out" test_core.c ../../src/tilt.c ../../src/pedal_core.c -lm
"$out"
