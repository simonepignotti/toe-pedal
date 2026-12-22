# USB MIDI

The pedal can send MIDI over its USB cable as well as Bluetooth. It needs new firmware on the board's USB chip, which
you flash once with a Raspberry Pi.

**Status:** flashed and tested on a board on 2026-12-22: USB MIDI both ways, the serial console, the debugger, and
switching between USB and Bluetooth. Going back to Seeed's firmware from the backup hasn't been tried.

## Why the USB chip needs firmware

On the V1.0 board, the USB-C data lines go only to a small helper chip, a SAMD11. The nRF54's own USB pins aren't
connected. As shipped, the SAMD11 is a debugger and a serial port. The firmware in [usb-bridge](../usb-bridge) adds a
MIDI port to those two:

```mermaid
flowchart LR
    N["nRF54LM20A<br/>pedal"] <-->|"serial line"| S["SAMD11<br/>USB chip"]
    S <--> M["<b>'Toe Pedal' MIDI port (new)</b>"]
    S <--> C["Serial console, as before"]
    S <--> D["Debugger, as before:<br/>flashing works the same way"]
    subgraph computer["Computer, over USB"]
        M
        C
        D
    end
```

## Switching between USB and Bluetooth

Nothing to do: plug the cable into the computer and the pedal uses USB; pull it and the pedal goes back to Bluetooth
within about a third of a second. Whichever takes over gets the current value right away. The calibration and all
settings are stored in the pedal, so they're the same both ways.

- **Connect Bluetooth once beforehand** in Audio MIDI Setup. It stays connected while you're on USB, ready to take over.
  The pedal can't make the Mac reconnect by itself.
- **In Ableton, turn on both inputs**, "Toe Pedal" and "Toe Pedal Bluetooth", with the same Track and Remote switches.
  Mappings go by channel and controller number, so one mapping covers both.
- **A charger isn't a computer**, so charging doesn't stop Bluetooth. A cable to a computer does, even if you only
  meant to charge.
- Values go one way at a time, so Ableton never gets them twice. To play two different devices, one on USB and one on
  Bluetooth, turn on **Send to USB and Bluetooth at once** on the settings page.
- Notes on channel 16 and the settings page work over either connection.

`pedal status` shows where values go.

## Flashing the USB chip

### What can go wrong

- Seeed's firmware is replaced. The one from the author's board is saved in
  [usb-bridge/backup-stock-firmware](../usb-bridge/backup-stock-firmware/README.md). For any other board, **make your own
  backup first** (step 3), because it may have another version.
- If the new firmware doesn't work, you lose USB flashing and the serial console until it's fixed. Bluetooth and
  charging keep working, and the Pi can always flash either chip again.

### 1. Build it

With the tools from [Building and flashing](building.md):

```sh
source env.sh
usb-bridge/build.sh
```

### 2. Wire it

Unplug the XIAO first. The pads are on the back of the board. A
[Seeed forum post](https://forum.seeedstudio.com/t/how-to-unbrick-a-dead-xiao-nrf54l15-lm20a/295684) has photos of them.

| Pi physical pin | Pi signal | XIAO back pad |
|---|---|---|
| 16 | GPIO23 | RST2 |
| 18 | GPIO24 | SWDIO2 |
| 20 | GND | GND |
| 22 | GPIO25 | SWCLK2 |

- **Use the pads ending in 2.** SWDIO, SWCLK and RST belong to the nRF54 (Seeed's V1.0 schematic, sheet 04).
- This is the SAMD11 wiring from [debug-with-raspberry-pi.md](debug-with-raspberry-pi.md) plus the reset wire, which
  lets the Pi stop the chip before its firmware gets in the way.
- To avoid soldering, use the XIAO expansion board [as a clip](expansion-board-as-clip.md).
- Don't connect 3.3 V or 5 V. The SAMD11 only has power while the XIAO's own USB cable is plugged in, so plug that into
  the Mac or a charger once the wires are on.

### 3. Back up Seeed's firmware

On the Mac, replacing `<user>@<pi>`:

```sh
ssh <user>@<pi> mkdir -p usb-bridge
scp usb-bridge/rpi.cfg usb-bridge/build/usb-bridge.bin <user>@<pi>:usb-bridge/
```

On the Pi, with OpenOCD installed (`sudo apt install openocd`):

```sh
cd ~/usb-bridge && sudo openocd -f rpi.cfg -c "init; reset halt" -c "at91samd bootloader" -c "dump_image seeed-a.bin 0 0x4000" -c "dump_image seeed-b.bin 0 0x4000" -c "dump_image seeed-user-row.bin 0x804000 0x40" -c "reset run; shutdown"
```

```sh
cd ~/usb-bridge && cmp seeed-a.bin seeed-b.bin && ls -l seeed-*.bin && od -A x -t x1 -N 64 seeed-a.bin
```

**Go on only if all of these are true:**

- OpenOCD printed `SWD DPIDR 0x0bc11477` and no errors
- `cmp` printed nothing, and the two files are 16384 bytes
- the bytes shown aren't all `00` or `ff`
- the bootloader size printed is 0. Anything else means part of the chip is write-protected

If OpenOCD says the chip is secured, stop: unlocking it erases it.

Copy the backup to the Mac before writing anything:

```sh
scp "<user>@<pi>:usb-bridge/seeed-*.bin" ~/Documents/
```

### 4. Flash

```sh
cd ~/usb-bridge && sudo openocd -f rpi.cfg -c "init; reset halt" -c "flash write_image erase usb-bridge.bin 0 bin" -c "verify_image usb-bridge.bin 0 bin" -c "reset run; shutdown"
```

It must print `verified`. Keep the separate `-c` parts: OpenOCD prints only the last result of each one. To go back to
Seeed's firmware, see [usb-bridge/backup-stock-firmware](../usb-bridge/backup-stock-firmware/README.md).

### 5. Check

Unplug the XIAO, remove the wires, and plug it into the Mac. If nothing shows up, try another cable first: one without
data lines looks just like firmware that doesn't start.

1. "Toe Pedal" shows up in Audio MIDI Setup's MIDI Studio.
2. `tools/console.py "pedal status"` says `USB MIDI: connected`.
3. The [settings page](../tools/settings.html) says "Connected over USB".
4. The debugger still answers. This pauses the pedal for a moment:

   ```sh
   openocd -f interface/cmsis-dap.cfg -c "adapter serial <board-serial>" \
       -f $SEEED_DIR/builder/board_build/nrf/nrf54lm20a.cfg \
       -c "nrf54lm20a.cpu configure -event examine-fail {echo LOCKED_NO_ERASE}" -c "init; halt; resume; shutdown"
   ```

## How it works

- [src/serial_link.h](../src/serial_link.h): console text and MIDI share the one serial line between the chips. Text is
  ASCII; each MIDI byte goes as two bytes with the top bit set, so they can't be confused. The USB chip also says ten
  times a second whether a computer is there. When that stops, the pedal goes back to Bluetooth. Seeed's firmware never
  says it, so with that the pedal simply stays on Bluetooth.
- [src/usb_midi.c](../src/usb_midi.c), [src/midi_out.c](../src/midi_out.c): the pedal's end, and the choice between USB
  and Bluetooth.
- [usb-bridge/src](../usb-bridge/src): the SAMD11 firmware. It drops old controller values when the computer is slow to
  read, so delay doesn't build up. The serial port always runs at 115200 baud inside, whatever the computer asks for.
- [usb-bridge/free-dap](../usb-bridge/free-dap): the debugger and USB code, from
  [free-dap](https://github.com/ataradov/free-dap) by Alex Taradov (BSD licence), commit `49a30aa`. Changes are marked
  "Toe pedal".

The firmware uses Seeed's USB IDs so that existing tools keep finding the board. That's fine for your own pedal, but not
for boards you'd give or sell to others.
