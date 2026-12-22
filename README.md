# Toe Pedal

A wireless expression pedal you wear on your shoe. Lift your toes and it sends a MIDI controller, such as expression,
volume or a filter, so both hands stay on the keyboard and there's no pedal to find in the dark.

<img src="3d-printed-case/preview/assembly_usb.png" alt="The case with its lid lifted, showing the board, battery and switch" width="420"> <img src="3d-printed-case/preview/closed.png" alt="The closed case with its strap slots" width="420">

- **Bluetooth MIDI**, to two devices at once, or **USB MIDI**, switching between them by itself
- **Freeze the value** with a quick sideways swivel of the toes, then walk or tap your foot freely
- **Any mounting angle:** a 10-second calibration works out how your foot moves
- **Settings page** in the browser with a live view, no app to install
- **No external sensors:** one small board, a battery and a 3D printed case

It's a hobby project that works for its author on macOS with Ableton Live and on an iPad. Other systems should work, since
it's standard MIDI, but haven't been tried.

## How it works

```mermaid
flowchart LR
    F(["Foot"]) -->|tilt| IMU

    subgraph shoe["On the shoe"]
        IMU["Motion sensor"] --> CPU["Main chip:<br/>foot angle to<br/>MIDI value"]
        CPU --> USBC["USB chip"]
    end

    CPU -->|Bluetooth MIDI| A["Computer, tablet"]
    USBC -->|USB MIDI| B["Computer"]
```

The board's motion sensor measures how far the foot is tilted. The main chip turns that into a value from 0 (foot at rest)
to 127 (toes fully up) and sends it. [Architecture](docs/architecture.md) explains the details with more diagrams.

## What you need

| Part | Notes |
|---|---|
| [Seeed XIAO nRF54LM20A **Sense**](https://wiki.seeedstudio.com/xiao_nrf54lm20a_getting_started/), hardware version **1.0** | The version without "Sense" has no motion sensor. Later hardware versions have different USB wiring and haven't been tried |
| 2.4 GHz antenna for its connector | Needed: without it, computers don't find the pedal |
| LiPo battery with protection, about 20 × 32 × 5 mm (502030, 250 mAh) | Other sizes work, but not in this case |
| Slide switch, JST-PH cables, strap up to 25 mm wide | See [the case](3d-printed-case/README.md) |
| 3D printer | For the case. Any other way to hold the board firmly on the shoe works too |
| Raspberry Pi with GPIO pins | Only for USB MIDI, once |

> **Take care with the battery.** A damaged or shorted LiPo can catch fire, and this one sits on your foot. Use one with a
> protection circuit, check its polarity before plugging it in, and don't use it if it's swollen or punctured.

## Getting started

1. **[Build and flash](docs/building.md)** the firmware. There are no ready-made downloads.
2. **[Print and assemble](3d-printed-case/README.md)** the case.
3. **Calibrate:** strap the pedal to the top of your shoe, press the button and hold your foot still at rest. When the
   green LED blinks, hold your toes up.
4. **[Connect](docs/using.md#connecting)** to "Toe Pedal" over Bluetooth, and map it in your music software.
5. **[USB MIDI](docs/usb-midi.md)**, if you want it. This replaces the firmware of the board's USB chip.

## Documentation

| Page | For |
|---|---|
| [Using the pedal](docs/using.md) | Playing, connecting, the settings page, LEDs, console commands |
| [Building and flashing](docs/building.md) | Setting up the tools, building, flashing, tests |
| [Architecture](docs/architecture.md) | How it works inside, with diagrams |
| [USB MIDI](docs/usb-midi.md) | Adding MIDI to the USB port |
| [Case](3d-printed-case/README.md) | Printing, wiring, assembly |
| [Firmware statistics](docs/firmware-stats.md) | Memory use and processor load |
| [Debugging with a Raspberry Pi](docs/debug-with-raspberry-pi.md) | When USB doesn't reach the board |
| [Expansion board as a clip](docs/expansion-board-as-clip.md) | Reaching the USB chip's pads without soldering |

## Known limits

- **A paired Mac may not reconnect by itself** after the pedal has been switched off. There's [a small
  app](docs/using.md#reconnecting-a-mac-with-one-click) for that.
- **Everything around it is made for a Mac:** the flashing instructions, the console tool and the reconnect app.
- **Battery life** hasn't been measured.
- **There's no update over Bluetooth.** New firmware needs a USB cable.

## Licence

[MIT](LICENSE) for this project's own code, documentation and case design. Some files belong to others and have their own
terms, including Seeed's original firmware for the USB chip: see [THIRD_PARTY.md](THIRD_PARTY.md).
