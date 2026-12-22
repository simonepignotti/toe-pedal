#!/bin/sh
# Builds and runs the host tests for the Zephyr-free code.
set -e
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/toe_pedal_test"
src=../../src
cflags="-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -I$src"

echo "core:"
cc $cflags -o "$out" test_core.c $src/tilt.c $src/pedal_core.c -lm
"$out"
echo "remote:"
cc $cflags -o "$out" test_remote.c $src/midi_rx.c $src/params.c $src/remote_proto.c $src/host_table.c $src/tilt.c $src/pedal_core.c -lm
"$out"
echo "battery:"
cc $cflags -o "$out" test_battery.c $src/battery_gauge.c -lm
"$out"
echo "usb:"
usb=../../usb-bridge
cc $cflags -I$usb/src -isystem $usb/free-dap/usb -o "$out" test_usb.c $usb/src/midi_events.c $usb/src/usb_descriptors.c $src/midi_rx.c
"$out"
echo "out:"
cc $cflags -o "$out" test_out.c $src/midi_out.c
"$out"
echo "hosts:"
cc $cflags -o "$out" test_hosts.c $src/host_table.c
"$out"
