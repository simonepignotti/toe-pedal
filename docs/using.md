# Using the pedal

- [Playing](#playing)
- [Calibrating](#calibrating)
- [What the LEDs mean](#what-the-leds-mean)
- [Connecting](#connecting)
- [Several Bluetooth devices](#several-bluetooth-devices)
- [Settings page](#settings-page)
- [Control over MIDI](#control-over-midi)
- [Battery](#battery)
- [Serial console](#serial-console)

## Playing

| You do | It does |
|---|---|
| Raise the toes, heel down | Value goes from 0 (rest) to 127 (toes fully up, as calibrated) |
| Swivel the toes sideways and back, quickly | Freeze the value. Then you can move freely, step, or stand on that foot |
| Swivel again | Unfreeze. With pickup on, the value holds until your foot gets within 10 steps of the frozen value (or passes it), so any jump is small |
| Press the on-board button | Calibrate |
| Hold the on-board button 5 s | Disconnect and forget all Bluetooth devices |

**The swivel** turns the foot sideways, which doesn't change the tilt the pedal measures, so the gesture itself doesn't
move the value. To count as a swivel:

- the outward flick must be faster than the threshold (250 degrees per second by default) and cover at least 8 degrees;
- the toes must come back most of the way, to within a third of how far they went, within 0.8 s of the start. The way back
  can be at any speed.

Slow turns, one-way turns and small twitches don't count.

The toes usually lift a little as they swivel. As soon as the outward flick is fast enough, the output goes back to the
value from just before the swivel and holds it, so the lift isn't heard. If the toes don't come back in time, it wasn't a
swivel, and the output follows the foot again.

If swivels are missed or happen by accident, change **Speed needed** on the settings page. The bar below it shows how fast
your swivels are.

## Calibrating

Once each time you mount the pedal differently:

1. Press the button. The red LED blinks.
2. Heel down, foot relaxed where it rests: hold still for about a second.
3. When the green LED blinks, raise the toes all the way and hold still for about a second.
4. The green LED stays on for a second: done.

The board can sit at any angle, because calibration works out the axis your foot turns about. It's stored, so it survives
switching off. If it fails, the earlier calibration is kept.

## What the LEDs mean

| LED | Meaning |
|---|---|
| Red blinking fast | Calibration: hold the foot at rest |
| Green blinking fast | Calibration: hold the toes up |
| Green on for a second | Calibration done |
| Red on for a second | Calibration failed |
| Short red blink every second | Not calibrated yet |
| Red on | Frozen |
| Red blinking slowly | Unfrozen, waiting for the foot to reach the frozen value |
| Short blue blink every 2 s | Nobody is listening, over USB or Bluetooth |
| Blue on for a second | All Bluetooth devices forgotten |
| Long yellow blink every 5 s | Battery below 20% |
| Two quick yellow blinks every 5 s | Battery below 10% |

There's no battery warning while charging or calibrating.

## Connecting

The steps are for a Mac and Ableton Live, which the pedal was made with. It speaks standard MIDI, so other systems and
programs should work, but only macOS and an iPad have been tried.

**Bluetooth:**

1. Open **Audio MIDI Setup**, choose **Window → Show MIDI Studio**, click the **Bluetooth** icon, and click **Connect** next
   to "Toe Pedal". Accept the pairing request.
2. In Ableton, under **Settings → Link, Tempo & MIDI**, set the "Toe Pedal" input to **Track** and/or **Remote**. Remote is
   for mapping any parameter; Track sends the controller into a track's instrument.
3. To map, enter MIDI Map mode, click the parameter and move your foot.

On an iPad or iPhone, connect from a music app that supports Bluetooth MIDI, such as GarageBand.

**USB:** plug the pedal into the computer and it uses USB by itself. Pull the cable and it goes back to Bluetooth, with the
same calibration and settings. This needs a one-time change to the board's USB chip, described in [USB MIDI](usb-midi.md).
Until then the USB port only charges and gives the serial console.

**USB and Bluetooth at once:** for different devices, such as a Mac on USB and an iPad on Bluetooth, turn on **Send to USB
and Bluetooth at once** on the settings page. It's off by default. The pedal can't tell whether both lead to the same
computer; if they do, leave it off, or that computer gets every value twice.

### Reconnecting a Mac with one click

The pedal can't call a device, so the device has to connect. On macOS 27.2 a paired Mac didn't do that by itself after the
pedal restarted, so check the connection before you play. You can click Connect in Audio MIDI Setup, or use the small
"Reconnect MIDI" app in this repository. It connects every Bluetooth MIDI device the Mac knows that is switched on, shows
a notification and quits. Each device must have been connected once in Audio MIDI Setup.

1. Build it, which needs Apple's command line tools (`xcode-select --install`), and put it in Applications:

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

If another device holds the pedal and you can't reach it, plug the pedal into a computer and disconnect that device from
the settings page there. Holding the on-board button 5 s disconnects and forgets all devices.

With one device connected, a scanner may still see a Bluetooth device without a name. Paired devices need that to come
back; the radio ignores everyone else.

## Settings page

![The settings page, with the live value, battery, MIDI settings and Bluetooth devices](images/settings-page.png)

Download the repository and open [tools/settings.html](../tools/settings.html) in Chrome, press **Connect** and allow
MIDI. It's a single file that needs no internet connection. Safari can't run it, because it has no Web MIDI.

It shows the live value, walks through calibration, lists the Bluetooth devices, and changes every setting while you play.
Settings are saved in the pedal a second after the last change. The line under the title says whether the page is
connected over USB or Bluetooth.

**Backup:** the page saves the settings to a JSON file with named values and units, such as `"swivel_speed_deg_per_s":
130`, which you can read and edit. Restoring lists what will change and asks first. A file with a wrong value changes
nothing, and settings missing from the file stay as they are. The calibration isn't in the backup, since it belongs to
how the board sits on the shoe.

**No password:** any device that is connected can change the settings.

## Control over MIDI

The pedal listens for notes on **channel 16**, so you can control it from a clip or another controller:

| Note | Ableton's name | What it does |
|---|---|---|
| 0 | C-2 | Start calibration |
| 1 | C#-2 | Freeze or unfreeze |

In Ableton, turn on the **Track** output for "Toe Pedal" in the MIDI settings, set a MIDI track's output to it on
channel 16, and play the note from a clip.

To write your own settings program, see [the messages](architecture.md#messages-for-settings-and-status).

## Battery

The percentage comes from the battery voltage and a typical LiPo discharge curve, so it's an estimate, roughest in the
flat middle of the curve. It shows on the settings page and in `pedal status`, with the voltage and whether it's charging.
It's also sent through the standard Bluetooth Battery Service, but macOS didn't show it when tested.

While charging it reads a little high, and stays at 99% until the charger reports that it's done. With USB power and no
battery attached it may read as charging or full, because the power chip can't tell that the battery is missing.

With the power switch of the [printed case](../3d-printed-case/README.md), the switch must be on for the battery to charge.

## Serial console

The USB port is also a serial console at 115200 baud. Use any serial program, such as `screen /dev/cu.usbmodem* 115200`, or
send single commands on a Mac with `tools/console.py "pedal status"`. Type `pedal` for the commands. Every change is saved.

| Command | What it does |
|---|---|
| `pedal status` | Calibration, foot angle, value, settings, connections, battery |
| `pedal stream on` / `off` | Print angle, fastest swivel and value with a bar, 20 times a second |
| `pedal cal` | Calibrate, same as the button |
| `pedal freeze` | Freeze or unfreeze, same as the swivel |
| `pedal send <0-127>` | Send a value, for MIDI mapping without moving |
| `pedal cc <0-119>`, `pedal ch <1-16>` | Controller and channel (default 11 on channel 1). 1 = mod wheel, 2 = breath, 4 = foot |
| `pedal curve <25-400>` | Response exponent x100. 100 linear; 200 gives finer control near rest |
| `pedal dead <lo> <hi>` | Percent of travel that still sends 0, and that already sends 127 (default 4 and 4) |
| `pedal smooth <0-200>` | Output smoothing in ms (default 15) |
| `pedal fusion <50-2000>` | How long the gyro is trusted before gravity corrects it, in ms (default 300) |
| `pedal swivel on`/`off`/`<100-1000>` | Swivel freeze on or off, or its speed threshold in degrees per second |
| `pedal lookback <0-300>` | Freeze the value from this many ms before the swivel began (default 100) |
| `pedal pickup on`/`off`/`<1-40>` | Wait for the foot after unfreezing (default on), or how close it must get in steps (default 10) |
| `pedal both on`/`off` | Send to USB and Bluetooth at once (default off: USB first) |
| `pedal defaults` | Reset settings, keeping the calibration |
| `pedal open` | Let new Bluetooth devices find the pedal for 2 minutes |
| `pedal forget` | Disconnect and forget all Bluetooth devices |
