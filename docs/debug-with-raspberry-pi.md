# Debugging the XIAO nRF54LM20A with a Raspberry Pi 4

How to use a Raspberry Pi 4 as an SWD probe, with OpenOCD driving its GPIO pins.

**Status:** the SAMD11's wiring and settings were used successfully to read and flash that chip. **The nRF54 parts of this
guide haven't been tried.** They come from the OpenOCD 0.12 and Seeed config files.

**You normally don't need this.** The board has its own debugger, a SAMD11 chip behind the USB-C port. Use it for
flashing and the serial console (see [Building and flashing](building.md#3-flash)). A Pi is useful if:

- the SAMD11's firmware is broken, or you want to replace it (for USB MIDI, follow [that guide](usb-midi.md) instead), or
- the USB debugger can't reach the nRF54.

## What you need

- Raspberry Pi 4 with Raspberry Pi OS and network access
- XIAO nRF54LM20A and its USB-C cable
- For the SAMD11: the XIAO expansion board used [as a clip](expansion-board-as-clip.md), a 2-pin header held against the
  back pads with a clothespin, or a soldering iron
- For the nRF54: the XIAO expansion board, if its debug header reaches this XIAO (step 1), or a soldering iron
- 3 Dupont wires, 10-20 cm, female on the Pi's end
- A multimeter

## 1. Find the right pads

Each chip has its own pair of debug pads on the back of the XIAO:

| Chip | Pads |
|---|---|
| nRF54LM20A | SWDIO, SWCLK |
| SAMD11 | **SWDIO2, SWCLK2** |

The SAMD11 pads come from a [Seeed forum post](https://forum.seeedstudio.com/t/how-to-unbrick-a-dead-xiao-nrf54l15-lm20a/295684)
with photos and a diagram for the nRF54LM20A. Seeed's wiki pin map lists one SWDIO/SWCLK pair for both chips, so
confirm which chip answers (step 4) before writing anything.

**For the SAMD11, connect to the back pads.** A XIAO plugged normally into the expansion board doesn't connect them to its
SWD header. To avoid soldering, see [Using the expansion board as a clip](expansion-board-as-clip.md).

**For the nRF54**, the expansion board's SWD header might work. Seeed says it doesn't suit the XIAO nRF54L15 because
the SWD pins are different, and doesn't mention the nRF54LM20A. With everything unpowered and the XIAO seated, test for
continuity from the header's SWDIO, SWCLK and GND to the XIAO's. If any doesn't beep, solder to the pads instead.

## 2. Wire it

Disconnect power from both boards first.

| Pi physical pin | Pi signal | For the SAMD11 | For the nRF54 |
|---|---|---|---|
| 18 | GPIO24 | SWDIO2 | SWDIO |
| 20 | GND | GND | GND |
| 22 | GPIO25 | SWCLK2 | SWCLK |

Connect one chip at a time.

- **Don't connect 3.3 V or 5 V.** Power the XIAO from its own USB cable.
- Any GND pin on the XIAO or expansion board will do.
- Pin 1 on the Pi is at the end of the header furthest from the USB ports. Odd pins are the inner row, even pins the
  row along the board edge, so all three wires are on the outer row.

## 3. Set up the Pi

On the Pi:

```bash
sudo apt install openocd
```

```bash
mkdir -p ~/xiao-swd/interface
```

Create `~/xiao-swd/interface/rpi4.cfg`:

```
adapter driver linuxgpiod
adapter gpio swdio -chip 0 24
adapter gpio swclk -chip 0 25
```

Create `~/xiao-swd/identify.cfg`:

```
source [find interface/rpi4.cfg]
transport select swd
swd newdap chip cpu -expected-id 0
dap create chip.dap -chain-position chip.cpu
```

On a Raspberry Pi 5 the chip number may be 4 instead of 0; `gpiodetect` (package `gpiod`) lists them.

## 4. Identify the chip

Confirm which chip you're connected to before doing anything else. This only reads. Power the XIAO, then on the Pi:

```bash
cd ~/xiao-swd && sudo openocd -s . -f identify.cfg -c init -c "chip.dap info" -c shutdown
```

| `SWD DPIDR` | Chip |
|---|---|
| `0x6ba02477` | nRF54LM20A |
| `0x0bc11477` | SAMD11 |
| Error, or a value that changes between runs | Wiring fault, or something else driving the lines |

**Stop here if the ID isn't the chip you want.** The SAMD11 also drives the nRF54's lines when the USB debugger is in
use, so close OpenOCD on the Mac. If it still interferes while you work on the
nRF54, connect the XIAO's `RST2` pad, the SAMD11's reset, to GND. The expansion board's RESET pin isn't necessarily the
same signal. The USB console and debugger don't work while it's held. Remove the wire and power-cycle the board afterwards.

## 5. Work on the nRF54LM20A

> **Seeed's config can erase the whole chip by itself.** If it finds the nRF54 read-protected, it mass-erases it,
> including the calibration and settings. The commands below replace that behaviour with a message. Keep that part.

Copy Seeed's config and the built firmware from the Mac, from the repository's folder after `source env.sh`, replacing
`<user>@<pi>`:

```bash
scp $SEEED_DIR/builder/board_build/nrf/nrf54lm20a.cfg build/zephyr/zephyr.hex <user>@<pi>:xiao-swd/
```

### Check the connection

Halts the CPU briefly, prints its registers and lets it continue. Bluetooth may drop.

```bash
cd ~/xiao-swd && sudo env OPENOCD_INTERFACE=rpi4 openocd -s . -f nrf54lm20a.cfg \
    -c "nrf54lm20a.cpu configure -event examine-fail {echo LOCKED_NO_ERASE}" \
    -c "init; halt" -c reg -c "resume; shutdown"
```

If it prints `LOCKED_NO_ERASE`, OpenOCD couldn't access the CPU: the chip may be protected, or the connection bad.
Don't erase until you've ruled out the wiring.

### Flash

Doesn't erase first, so the calibration and settings are kept.

```bash
cd ~/xiao-swd && sudo env OPENOCD_INTERFACE=rpi4 openocd -s . -f nrf54lm20a.cfg \
    -c "nrf54lm20a.cpu configure -event examine-fail {echo LOCKED_NO_ERASE}" \
    -c "init; halt; nrf54lm20a-load zephyr.hex" \
    -c "mww 0x5004e008 1; sleep 10; mww 0x5004e500 0" \
    -c "reset halt" -c "verify_image zephyr.hex" -c "reset run; shutdown"
```

It must print `verified`. Keep the `mww` line: it stores the last bytes, which Seeed's load command leaves in the chip's
write buffer and a restart would lose.

### Debug with GDB

1. On the Pi, start OpenOCD and leave it running:

   ```bash
   cd ~/xiao-swd && sudo env OPENOCD_INTERFACE=rpi4 openocd -s . -f nrf54lm20a.cfg \
       -c "nrf54lm20a.cpu configure -event examine-fail {echo LOCKED_NO_ERASE}"
   ```

2. On the Mac, forward the GDB port and leave that running too:

   ```bash
   ssh -N -L 3333:localhost:3333 <user>@<pi>
   ```

3. In another Mac terminal, open the ELF from the **same build** that's on the board, using the Zephyr SDK's GDB:

   ```bash
   arm-zephyr-eabi-gdb build/zephyr/zephyr.elf -ex "target extended-remote localhost:3333"
   ```

Useful GDB commands: `monitor halt`, `bt`, `info registers`, `break main`, `monitor reset halt`, `continue`. Bluetooth
disconnects if the CPU stays halted. Use `monitor resume` before quitting so the pedal keeps running.

## 6. Work on the SAMD11

Only continue if step 4 showed `0x0bc11477`.

**Back up its firmware before writing anything.** This reads its 16 KB of flash twice and compares the copies:

```bash
cd ~/xiao-swd && sudo openocd -s . -f interface/rpi4.cfg -c "set CPUTAPID 0x0bc11477" -f target/at91samdXX.cfg \
    -c "init; halt; dump_image samd11-a.bin 0 0x4000; dump_image samd11-b.bin 0 0x4000; resume; shutdown"
```

```bash
cd ~/xiao-swd && cmp samd11-a.bin samd11-b.bin && ls -l samd11-*.bin && od -A x -t x1 -N 64 samd11-a.bin
```

The files must be identical, 16384 bytes, and not all `00` or `ff`. Copy one somewhere safe. If the read fails, the
chip may be read-protected. You then can't make a backup, and unlocking it erases it.

This repository has [a copy of Seeed's original firmware](../usb-bridge/backup-stock-firmware/README.md) with steps to
restore it. The forum post above attaches another one, which has different contents. To install the pedal's own firmware,
which keeps the debugger and the console, see [USB MIDI](usb-midi.md).

## Troubleshooting

| Problem | Try |
|---|---|
| `linuxgpiod` isn't a known driver | This OpenOCD was built without it. `openocd -c "adapter list" -c shutdown` shows what's available |
| Can't open the GPIO chip, or the line is busy | Use `sudo`, check the chip number with `gpiodetect`, and close other programs using GPIO24 or 25 |
| No DPIDR | Check XIAO power, GND, and that SWDIO and SWCLK aren't swapped. Repeat the continuity test |
| Works only sometimes | Shorten the wires. Hold the SAMD11 in reset when working on the nRF54 |
| The wrong chip answers | See step 4. Don't continue with the other chip's config |
| USB console missing afterwards | Remove any `RST2` wire and power-cycle the board |

## When finished

Unpower both boards, remove the wires, reconnect the XIAO by USB and check that `pedal status` answers.

## Sources

- [Seeed: XIAO expansion board](https://wiki.seeedstudio.com/Seeeduino-XIAO-Expansion-Board/)
- [Seeed: XIAO nRF54LM20A](https://wiki.seeedstudio.com/xiao_nrf54lm20a_getting_started/) (pin map)
- [Seeed forum: How to unbrick a dead XIAO nRF54L15/LM20A](https://forum.seeedstudio.com/t/how-to-unbrick-a-dead-xiao-nrf54l15-lm20a/295684)
  (SAMD11 pads; one user's post)
- Seeed's `nrf54lm20a.cfg`, and OpenOCD's `target/at91samdXX.cfg` and `interface/raspberrypi-native.cfg`
