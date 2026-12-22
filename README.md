# Toe pedal

A hands-free expression pedal: a XIAO nRF54LM20A (rev 1.0) strapped to the top of the shoe. Raising the toes with
the heel down sends a MIDI controller (CC 11, Expression, by default) over Bluetooth LE MIDI, or over USB once the
board's USB chip has the pedal's firmware ([docs/usb-midi.md](docs/usb-midi.md)). It uses only the board's own IMU
(LSM6DS3TR-C), so there's no wiring: board, LiPo on the battery pads, strap.

## Playing it

| You do | It does |
|---|---|
| Raise the toes, heel down | Value goes from 0 (rest) to 127 (toes fully up, as calibrated) |
| Swivel the toes sideways and back, quickly | Freeze the value. Then you can move freely, step, or stand on that foot |
| Swivel again | Unfreeze. With pickup on, the value holds until your foot gets within 10 steps of the frozen value (or passes it), so any jump is small |
| Press the on-board button | Calibrate |
| Hold the on-board button 5 s | Disconnect and forget all Bluetooth devices |

The swivel rotates the foot about the vertical, which doesn't change the pitch the pedal measures, so the gesture
itself doesn't move the value. The outward flick must be faster than the swivel threshold (250 deg/s by default) and
cover at least 8 degrees; the return can be at any speed, as long as the toes come back most of the way (to within a
third of how far they went) within 0.8 s of the start. Slow turns, one-way turns and small twitches don't count.
In `pedal stream on`, the dps column is the fastest swivel since the previous line.

The toes usually lift a little as they swivel. As soon as the outward flick passes the threshold, the output goes
back to the value from just before the swivel and holds it, so the lift isn't heard. If the toes don't come back
within 0.8 s, it wasn't a swivel, and the output follows the foot again.

**Calibrate** once per mounting: press the button (red LED blinks), stand or sit with the heel down and the foot
relaxed, and hold still about a second. When the green LED blinks, raise the toes all the way and hold still about
a second. The green LED stays on for a second when done. The board can be mounted at any angle: calibration works out
the axis. It's stored, so it survives power-off.

**LEDs:** red blinking = calibration, rest; green blinking = calibration, toes up; short red blink every second =
not calibrated; red on = frozen; red slow blink = waiting for pickup; short blue blink every 2 s = no computer
listening. On top of those, for the battery: one long yellow blink every 5 s = below 20%; two quick yellow blinks every
5 s = below 10%. No battery warning while charging or calibrating.

## Connecting to the Mac and Ableton

1. Open **Audio MIDI Setup**, then **Window → Show MIDI Studio**, click the **Bluetooth** icon (Configure Bluetooth),
   and click **Connect** next to "Toe Pedal".
2. In Ableton: **Settings → Link, Tempo & MIDI**, set "Toe Pedal" Input to **Track** and/or **Remote**.
   Remote is for MIDI-mapping any parameter; Track sends the CC into a track's instrument.
3. To map: enter MIDI Map mode, click the parameter, then move your foot (or type `pedal send 64` on the serial
   console so you don't need to move).

macOS doesn't always reconnect Bluetooth MIDI devices by itself after sleep or reboot, so check Audio MIDI Setup as
part of soundcheck.

**USB instead of Bluetooth:** plug the pedal into the computer and it uses USB by itself; pull the cable and it goes
back to Bluetooth, with the same calibration and settings. This needs a one-time change to the board's USB chip: see
[docs/usb-midi.md](docs/usb-midi.md).

**USB and Bluetooth at once:** for two different devices, such as a Mac on USB and an iPad on Bluetooth, turn on **Send to
USB and Bluetooth at once** on the settings page. It's off by default and stays as you leave it. The pedal can't tell
whether both are the same computer; if they are, turn it off, or that computer gets every value twice.

## Several Bluetooth devices

The pedal asks each device to pair, remembers up to eight, and connects to two at once. Both get the same values. A
device that declines pairing can still be used.

| Connected | Who can connect |
|---|---|
| None | Any device |
| One | Paired devices only, unless you press **Make visible to new devices** on the settings page (2 minutes) |
| Two | Nobody |

The settings page lists the paired and connected devices by name:

- **Disconnect** and **Disconnect all** keep the pairing.
- **Forget** also removes the pairing from the pedal. To pair that device again, first remove "Toe Pedal" from its own
  Bluetooth settings.
- A ninth pairing replaces the device that hasn't connected for the longest time.

If you can't reach a device that holds the pedal, plug the pedal into a computer and disconnect it from the page there.
Holding the on-board button 5 s disconnects and forgets all devices.

**Reconnecting:** the pedal can't call a device, so the device has to connect. On macOS 27.2 a paired Mac didn't do so by
itself after the pedal restarted. Connect from Audio MIDI Setup, or with the small app below.

### Reconnect the Mac with one click

"Reconnect MIDI" connects every Bluetooth MIDI device the Mac knows that is switched on, shows a notification and quits.
A device must have been connected once in Audio MIDI Setup.

1. Build it, which needs Apple's command line tools, and put it in Applications:

   ```sh
   tools/reconnect-midi/build.sh
   cp -R "tools/reconnect-midi/build/Reconnect MIDI.app" /Applications/
   ```

2. Open it once and allow Bluetooth. macOS asks again after each new build.
3. In Shortcuts, make a shortcut with the action **Open App** and choose Reconnect MIDI. Give it a keyboard shortcut or put
   it in the menu bar.

It takes about 2 seconds, or 10 when a device isn't found. After switching the pedal off and on, wait about 5 seconds:
until then the Mac still thinks it's connected. The app makes the same request as the Connect button in Audio MIDI Setup,
which Apple doesn't document, so a macOS update could break it.

With one device connected, a scanner may still see a Bluetooth device without a name. Paired devices need that to come
back; everyone else is ignored by the radio.

## Control from the Mac

**From Ableton, or anything that sends MIDI:** the pedal listens for notes on **channel 16**.

| Note | Ableton's name | What it does |
|---|---|---|
| 0 | C-2 | Start calibration |
| 1 | C#-2 | Freeze or unfreeze |

In Ableton, turn on the **Track** output for "Toe Pedal" in the MIDI settings, set a MIDI track's output to it on
channel 16, and play the note from a clip. Everything else sent to the pedal is ignored.

**Settings page:** open [tools/settings.html](tools/settings.html) in Chrome, press **Connect** and allow MIDI. It shows
the live value, walks through calibration, and changes every setting while you play. Settings are saved a second after
the last change. Safari can't run it because it has no Web MIDI. The page only asks for live data while it's on screen.

**Backup:** the page saves the settings to a JSON file with named values and units, such as `"swivel_speed_deg_per_s":
130`, which you can read and edit. Restoring lists what will change and asks first. A file with a wrong value changes
nothing, and settings missing from the file stay as they are. The calibration isn't in the backup, since it belongs to
how the board sits on the shoe.

**How the page finds the pedal:** it sends MIDI devices the standard Identity Request, and the pedal answers with its
maker, family and model, and whether the answer went out over USB or Bluetooth. Port names don't matter, so it works
whatever the system or you call the pedal. Ports with "Toe Pedal" in the name are asked first, only to be quicker. Other
devices get nothing but that question.

The messages behind the page are described in `src/remote_proto.h`.

## Battery

The percentage comes from the battery voltage and a typical LiPo discharge curve, so it's an estimate, roughest in the
flat middle of the curve. It shows:

- on the settings page and in `pedal status`, with the voltage and whether it's charging;
- through the standard Bluetooth Battery Service (percentage only), for the computer's own battery indicator.

While charging it reads a little high, and stays at 99% until the charger reports that it's done. With USB power and no
battery attached it may read as charging or full, because the power chip can't tell that the battery is missing.

## Serial console

115200 baud on the board's USB port. Type `pedal` for the commands. Every change is saved.

| Command | What it does |
|---|---|
| `pedal status` | Calibration, foot angle, value, settings, Bluetooth link and interval, battery |
| `pedal stream on` / `off` | Print angle, swivel rate and value with a bar, 20 times a second |
| `pedal cal` | Calibrate, same as the button |
| `pedal freeze` | Freeze or unfreeze, same as the swivel |
| `pedal send <0-127>` | Send a value, for MIDI mapping |
| `pedal cc <0-119>`, `pedal ch <1-16>` | Controller and channel (default 11 on channel 1). 1 = mod wheel, 2 = breath, 4 = foot |
| `pedal curve <25-400>` | Response exponent x100. 100 linear; 200 gives finer control near rest |
| `pedal dead <lo> <hi>` | Percent of travel that still sends 0, and that already sends 127 (default 4 and 4) |
| `pedal smooth <0-200>` | Output smoothing in ms (default 15) |
| `pedal fusion <50-2000>` | How long the gyro is trusted before gravity corrects it, in ms (default 300) |
| `pedal swivel on`/`off`/`<100-1000>` | Swivel freeze on or off, or its speed threshold in deg/s |
| `pedal lookback <0-300>` | Freeze the value from this many ms before the swivel began (default 100) |
| `pedal pickup on`/`off`/`<1-40>` | Wait for the foot after unfreezing (default on), or how close it must get in steps (default 10) |
| `pedal both on`/`off` | Send to USB and Bluetooth at once (default off: USB first) |
| `pedal defaults` | Reset settings, keeping the calibration |
| `pedal open` | Let new Bluetooth devices find the pedal for 2 minutes |
| `pedal forget` | Disconnect and forget all Bluetooth devices |

## How it works

- `src/imu.c`: the IMU at 416 Hz (+-4 g, +-1000 dps) over I2C, woken by its data-ready interrupt.
- `src/tilt.c`: complementary filter. Calibration gives the gravity direction at rest and at toes up; their cross
  product is the pedal axis. The gyro rate about that axis moves the angle and the accelerometer corrects drift. The
  accelerometer is ignored when its reading is far from 1 g (impacts, stomps).
- `src/pedal_core.c`: dead zones, curve, smoothing, a hysteresis of 0.75 steps so a still foot sends nothing, the
  swivel gesture, freeze with lookback, pickup, and the calibration capture.
- `src/ble_midi.c`: the standard BLE-MIDI service. Asks for an 11.25-15 ms connection interval. At most two messages
  queue on each connection; when it's busy the newest value replaces older unsent ones, so delay doesn't build up.
- `src/ble_hosts.c`: pairing, who can connect, and the devices' names. `src/host_table.c` keeps the list.
- `src/usb_midi.c`: MIDI over the serial line to the USB chip, shared with the console. `usb-bridge/` is that chip's
  firmware. `src/midi_out.c` picks USB, Bluetooth or both.
- `src/midi_rx.c`: parses MIDI from the host, including messages split over packets.
- `src/remote_proto.c`, `src/remote.c`: the SysEx messages for the settings page, and the channel 16 notes. Controller
  values always go out before these.
- `src/battery.c`: reads the nPM1300 power chip every 2 s at low priority. `src/battery_gauge.c`: voltage to percentage,
  smoothing, and the low-battery LED pattern.
- `src/params.c`: the settings and their ranges, shared by the console and the settings page.
- `src/shell.c`, `src/config.c`: console commands and stored settings.

`tilt.c`, `pedal_core.c`, `midi_rx.c`, `midi_out.c`, `params.c`, `remote_proto.c`, `host_table.c` and `battery_gauge.c` have
no Zephyr dependencies.
`tests/host/run.sh` tests them on the Mac: the pedal logic against a simulated foot with the board at several mounting
angles, the parser with split, malformed and random packets, the battery gauge, the choice between USB and
Bluetooth, the list of Bluetooth devices, and the USB chip's MIDI conversion and descriptors.

Size and processor load: [docs/firmware-stats.md](docs/firmware-stats.md).

## Build and flash

```sh
source ../matter-thread/env.sh
A=$PWD
(cd $NCS_DIR && west build -p -b $XIAO_BOARD -d $A/build $A --no-sysbuild \
    -- -DBOARD_ROOT=$SEEED_DIR/zephyr/nrf)

tools/flash.sh <board-serial>
```

Find the board serial in the USB descriptors (`ioreg -p IOUSB -l | grep "USB Serial"`); `nrfutil device list`
doesn't see the board's CMSIS-DAP debugger. Flashing doesn't erase, so the calibration and
paired devices survive.

**Don't flash with Seeed's `nrf54lm20a-load` alone.** It leaves the last bytes in the chip's write buffer, and the restart
loses them. The program can then crash, or go wrong in ways that are hard to explain, although reading it back before the
restart looks fine. `tools/flash.sh` stores them and checks the program after the restart.

To wipe everything first, run
`-c "init; nrf54l_mass_erase; shutdown"` in a separate OpenOCD call. Seeed's config also mass-erases on its own when
it finds the chip read-protected, as boards come from the factory.
