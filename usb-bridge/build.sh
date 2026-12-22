#!/bin/sh
# Builds the SAMD11 firmware into usb-bridge/build. CC is any arm-none-eabi or arm-zephyr-eabi gcc.
set -e
cd "$(dirname "$0")"
CC=${CC:-arm-zephyr-eabi-gcc}
command -v "$CC" >/dev/null || { echo "$CC not found: source env.sh (see docs/building.md), or set CC" >&2; exit 1; }
TOOLS=${CC%gcc}
mkdir -p build

"$CC" -mcpu=cortex-m0plus -mthumb -std=gnu11 -Os -flto -W -Wall -Werror \
	-ffunction-sections -fdata-sections -funsigned-char -funsigned-bitfields -nostartfiles \
	-D__SAMD11D14AU__ -DDONT_USE_CMSIS_INIT -DF_CPU=48000000 \
	-Isrc -I../src -Ifree-dap -Ifree-dap/usb -Ifree-dap/include \
	-Wl,--gc-sections -T free-dap/samd11d14_nobl.ld -Wl,-Map=build/usb-bridge.map \
	src/*.c free-dap/dap.c free-dap/startup_samd11.c free-dap/usb/*.c \
	-o build/usb-bridge.elf "$@"
"${TOOLS}objcopy" -O binary build/usb-bridge.elf build/usb-bridge.bin
"${TOOLS}size" build/usb-bridge.elf
