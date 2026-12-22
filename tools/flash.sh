#!/bin/sh
# Flashes a build of the pedal's firmware over USB and checks it after a restart:
#
#     source env.sh
#     tools/flash.sh <board serial> [build folder]
#
# Use this rather than Seeed's nrf54lm20a-load alone. The chip collects writes in a small buffer, and that command
# never tells it to store the last one, so a restart loses up to a few dozen bytes of the program. Reading back
# before the restart doesn't show it. Nothing is erased: calibration, settings and pairings stay.
set -e
[ -n "$1" ] && [ -n "$SEEED_DIR" ] || { sed -n '2,6s/^# \{0,1\}//p' "$0"; exit 2; }
serial=$1
build=${2:-$(dirname "$0")/../build}
hex=$(cd "$build/zephyr" && pwd)/zephyr.hex
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# RRAMC: 0x008 stores the buffer, 0x400 says ready, 0x500 allows writing.
openocd -f interface/cmsis-dap.cfg -c "adapter serial $serial" \
	-f "$SEEED_DIR/builder/board_build/nrf/nrf54lm20a.cfg" -c "adapter speed 4000" \
	-c "nrf54lm20a.cpu configure -event examine-fail {echo LOCKED_NOT_ERASING}" \
	-c "init; halt; nrf54lm20a-load {$hex}" \
	-c "mww 0x5004e008 1; sleep 10; echo \"ready [mdw 0x5004e400]\"; mww 0x5004e500 0" \
	-c "reset halt; dump_image $tmp/flash.bin 0 0x1d1000; reset run; shutdown" >"$tmp/log" 2>&1 ||
	{ cat "$tmp/log" >&2; exit 1; }

python3 -I - "$hex" "$tmp/flash.bin" <<'END'
import sys
flash, base, total, wrong = open(sys.argv[2], "rb").read(), 0, 0, []
for line in open(sys.argv[1]):
    record = bytes.fromhex(line[1:].strip())
    count, address, kind, data = record[0], record[1] << 8 | record[2], record[3], record[4:-1]
    if kind == 4:
        base = int.from_bytes(data, "big") << 16
    elif kind == 2:
        base = int.from_bytes(data, "big") << 4
    elif kind == 0:
        total += count
        wrong += [base + address + i for i, b in enumerate(data) if flash[base + address + i] != b]
if wrong:
    sys.exit(f"FAILED: {len(wrong)} of {total} bytes are wrong after the restart, from 0x{wrong[0]:x}")
print(f"flashed and checked after a restart: {total} bytes")
END
