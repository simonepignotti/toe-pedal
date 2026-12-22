# Firmware statistics

Measured on 2026-12-22 on a XIAO nRF54LM20A V1.0, with the firmware of commit `10f25e6`.

## In short

- **Space:** the pedal's firmware uses 14% of the flash it can have and 10% of the RAM. There is room for about six more
  of the same size.
- **Load:** the processor is idle 94% of the time while the pedal reads the foot, and 88% with the settings page open.
- **USB chip:** its flash is 57% full. That's the tightest spot.

## Space: nRF54LM20A (the pedal)

| | Used | Available | Free |
|---|---|---|---|
| Flash for the program | 262,984 B (257 KB) | 1,904,640 B (1,860 KB) | 1,641,656 B (1,603 KB), 86% |
| RAM | 50,564 B (49 KB) | 523,264 B (511 KB) | 472,700 B (462 KB), 90% |
| Flash for settings and pairings | reserved | 36,864 B (36 KB) | not measured |

- The build prints 2,036 KB of flash, which includes the settings area at the end. The program has to stop before that.
- The RAM figure covers everything, thread stacks included: the firmware doesn't allocate memory while running.
- There's no bootloader and no second copy for updates over the air. That would halve the space for the program at most,
  which would still leave plenty.

What takes the space (`tools/stats.py size`, in bytes; leaves out about 4.5 KB of flash and 2 KB of RAM in gaps and tables):

| Part | Flash | RAM |
|---|---|---|
| Bluetooth radio (Nordic SoftDevice Controller, MPSL) | 55,972 | 6,165 |
| Bluetooth host | 53,907 | 15,201 |
| **The pedal's own code** | **39,614** | **6,181** |
| Console, logging and settings | 35,563 | 6,815 |
| Encryption, for pairing | 20,926 | 1,878 |
| Drivers | 19,498 | 912 |
| C library | 16,576 | 48 |
| Kernel and processor support | 16,311 | 11,121 |

## Space: SAMD11 (the USB chip)

| | Used | Available | Free |
|---|---|---|---|
| Flash | 9,280 B | 16,384 B | 7,104 B, 43% |
| RAM, without the stack | 1,996 B | 4,096 B | 2,100 B, which the stack also needs |

## Load

Averages over 15 s with the foot still, USB connected and Bluetooth advertising (`tools/stats.py load`):

| | Settings page closed | Settings page open |
|---|---|---|
| **Idle** | **94.1%** | **88.3%** |
| Main loop: motion sensor 416 times a second, value, routing | 3.8% | 4.2% |
| Sending MIDI to the USB chip | 0.0% | 5.3% |
| Serial console, including this measurement | 1.3% | 1.4% |
| Battery | 0.3% | 0.3% |
| Interrupts and the rest | 0.5% | 0.6% |

- For the open page, a test tool asked for the same live data as the page does.
- Sending to the USB chip counts as load because the processor waits for the 115,200 baud serial line. It gives way to
  the main loop, so it doesn't delay the foot's value.
- **Not measured: connected over Bluetooth, and a moving foot.** Both add load.
- Some radio interrupts may be counted as idle time, because the measurement can't see all of them.

**Thread stacks**, the most each has used since the restart in this measurement, without a Bluetooth connection:

| Thread | Used | Size |
|---|---|---|
| Bluetooth sending (`bt_tx_processor`) | 692 B | 904 B, 76% |
| Console (`shell_uart`) | 1,132 B | 2,048 B, 55% |
| Main loop (`main`) | 1,812 B | 4,096 B, 44% |
| Logging | 308 B | 768 B, 40% |
| Bluetooth long work (`BT LW WQ`) | 804 B | 2,104 B, 38% |
| Battery (`battery_tid`) | 456 B | 1,536 B, 29% |
| MIDI to the USB chip (`usb_midi_tx`) | 212 B | 768 B, 27% |
| Radio (`MPSL Work`) | 268 B | 1,024 B, 26% |
| Background work (`sysworkq`) | 608 B | 3,072 B, 19% |
| Bluetooth receiving (`BT RX WQ`) | 204 B | 2,200 B, 9% |

Pairing and connections use more of the Bluetooth stacks and `sysworkq` than this.

## Measuring again

Space, after a normal build:

```sh
tools/stats.py size
```

Load needs a firmware that measures run times, which adds 0.8 KB. Build it as in [Building and flashing](building.md), but
into another folder and with one more option. Flash it, measure, and flash the normal one again:

```sh
A=$PWD
(cd $NCS_DIR && west build -p -b $XIAO_BOARD -d $A/.cache/stats $A --no-sysbuild \
    -- -DBOARD_ROOT=$SEEED_DIR/zephyr/nrf -DEXTRA_CONF_FILE=$A/tools/stats.conf)
tools/flash.sh <board-serial> .cache/stats
tools/stats.py load
tools/flash.sh <board-serial>
```

Stack use also works with the normal firmware: type `kernel thread list` on the serial console.
