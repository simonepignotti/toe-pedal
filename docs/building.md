# Building and flashing

Done on a Mac with Apple silicon and macOS 27.2. Linux should work with other paths, but hasn't been tried.

## 1. Get the tools

| What | How |
|---|---|
| nRF Connect SDK **v3.4.2** with its toolchain | [Nordic's instructions](https://nrfconnectdocs.nordicsemi.com/ncs/latest/nrf/installation/install_ncs.html) |
| Seeed's board files | `git clone https://github.com/Seeed-Studio/platform-seeedboards` (used here: commit `a6fd41d`) |
| OpenOCD 0.12 | `brew install openocd` |
| Python 3 | For the checks in `tools/` |

Other SDK versions may need changes.

Then tell the scripts where everything is:

```sh
cp env.sh.example env.sh
```

Edit `env.sh`, and load it in each new terminal, from the repository's folder:

```sh
source env.sh
```

## 2. Build

```sh
A=$PWD
(cd $NCS_DIR && west build -p -b $XIAO_BOARD -d $A/build $A --no-sysbuild \
    -- -DBOARD_ROOT=$SEEED_DIR/zephyr/nrf)
```

A warning about `NRF_PLATFORM_LUMOS` is normal.

## 3. Flash

Plug the board into USB with a cable that carries data. Find its serial number:

```sh
ioreg -p IOUSB -l | grep "USB Serial"
```

```sh
tools/flash.sh <board-serial>
```

It should say `flashed and checked after a restart`. Flashing doesn't erase, so calibration, settings and pairings survive.

> **A new board may be erased the first time.** Boards come read-protected from the factory. `tools/flash.sh` then stops
> with an error instead of erasing. This erases the whole chip, after which flashing works:
>
> ```sh
> openocd -f interface/cmsis-dap.cfg -c "adapter serial <board-serial>" \
>     -f $SEEED_DIR/builder/board_build/nrf/nrf54lm20a.cfg -c "init; nrf54l_mass_erase; shutdown"
> ```

**Don't flash with Seeed's `nrf54lm20a-load` command alone.** It leaves the last bytes in the chip's write buffer, and the
restart loses them. The program can then crash, or go wrong in ways that are hard to explain, although reading it back
before the restart looks fine. `tools/flash.sh` stores them and checks the program after the restart.

**Older firmware:** the stored settings have a version. Newer firmware converts older ones, but going back to firmware from
before a change of version loses the calibration and settings.

## 4. USB MIDI (optional)

The board's second chip needs its own firmware once, which takes a Raspberry Pi: see [USB MIDI](usb-midi.md).

## Tests

```sh
tests/host/run.sh
```

They need only a C compiler, not the SDK or the board, and cover:

- the pedal logic, against a simulated foot with the board at several mounting angles;
- the MIDI parser, with split, malformed and random packets;
- the choice between USB and Bluetooth, and the list of Bluetooth devices;
- the settings messages, the battery gauge, and stored settings from older versions;
- the USB chip's MIDI conversion and USB descriptors.

## Size and load

`tools/stats.py` reports how much memory the firmware uses and how busy the processor is: see [Firmware
statistics](firmware-stats.md).
