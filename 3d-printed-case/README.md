# Case

A small 3D printed case that straps to the top of a shoe. It holds the board, a battery, a power switch and the antenna.
The lid snaps on, without screws.

<img src="preview/assembly_switch.png" alt="Case with lifted lid, seen from the switch end" width="400"> <img src="preview/support.png" alt="Inside: battery at the switch end, board on its support at the USB end" width="400">

Outside it measures 38 × 56.3 × 16.6 mm, including the wings for the strap. The one shown was printed in PLA on a Bambu Lab
P2S.

| File | What it is |
|---|---|
| `print/` | The three parts to print, base, lid and board support, as 3MF and STL. They already lie the right way up |
| `toe_pedal.scad` | The model, for OpenSCAD. All dimensions are settings at the top |
| `preview/` | Pictures |
| `ref/` | Seeed's 3D model of the board, for the previews ([not covered by this project's licence](../THIRD_PARTY.md)) |

## Parts

| Part | Size | Setting in the model |
|---|---|---|
| Seeed XIAO nRF54LM20A Sense V1.0, without pin headers | 17.8 × 21.1 mm | |
| LiPo battery with protection board, type 502030, 250 mAh, with a JST-PH plug | 20 × 32 × 5 mm | `batt` |
| Slide power switch with a mounting flange, 3 pins (often sold as SS12F15) | flange 19.5 mm long, body 10.5 × 5 mm | `sw_flange`, `sw_body` |
| 2.4 GHz flat (FPC) antenna with a U.FL plug | 9 × 37 × 0.25 mm | `antenna` |
| Short JST-PH lead that mates with the battery's plug | 3 to 4 cm | |
| JST-PH 2-pin extension cable, for the switch | about 6 cm from plug to plug | `jst` |
| Strap | up to 25 mm wide, 2 mm thick | `strap_w`, `strap_t` |
| Foam | 3 mm thick, for under the battery | |

Measure your battery and switch before printing: sizes vary between sellers.

## Printing

Settings that worked, on top of Bambu Studio's standard ones for a 0.4 mm nozzle and PLA:

| Setting | Value | Why |
|---|---|---|
| Layer height | 0.16 mm (first layer 0.2) | finer steps on the catches and the thin antenna slot |
| Wall loops | 4 | the thin walls and the lid's catches print solid, so they're stronger |
| Top / bottom layers | 5 / 5 | the lid prints solid above and below the antenna slot |
| Infill | 25%, gyroid | only the thicker parts have any |
| Supports, brim | none | nothing needs them |
| Thick bridges | off | keeps the antenna slot at its height |
| X-Y hole / contour compensation | 0 | the clearances are in the model |
| Seam | aligned | keeps the seam off the catches |

Don't let the slicer turn the parts: the lid prints with its top on the plate. All three take about 40 minutes.

## Wiring

```mermaid
flowchart LR
    B["LiPo battery"] -->|JST-PH| S["Switch cable:<br/>red wire goes through the switch,<br/>black wire straight on"]
    S -->|JST-PH| L["Lead soldered to<br/>BAT+ and BAT-<br/>under the board"]
    L --> X["XIAO"]
    A["Antenna, in the lid"] -->|U.FL| X
```

> **Check the polarity with a multimeter before plugging anything in.** JST-PH has no standard polarity, and a reversed
> battery can destroy the board.

1. **On the board:** solder the short lead to the BAT+ and BAT- pads underneath. Let the wires leave flat along the board,
   away from USB-C, so that they pass between the support's legs.
2. **Switch cable:** cut the red wire of the extension cable and solder both ends to the switch, one to the middle pin and
   one to an outer pin. It plugs in between the battery and the board's lead, so neither of those is cut.
3. **Antenna:** it needs about 3 cm of cable between the lid and the board's connector.

The switch must be on for the battery to charge over USB, because off disconnects the battery.

## Assembly

1. **Switch:** hold the flange flat against the inside of its wall with the lever through the slot, and glue both ends of
   the flange. Keep glue off the lever, and off the back of the flange, where the lid presses.
2. **Battery:** flat on the floor at the switch end, wires toward the USB end. There's a small ridge on the floor there.
   Put foam on the rest of the floor under the battery, so that it doesn't rest on the ridge's edge alone.
3. **Support:** on the floor at the USB end, open side toward the battery.
4. **Board:** on the support, with the USB-C socket in its opening and its lead between the legs.
5. **Cables:** plug everything together and lay both plug pairs side by side on the battery.
6. **Antenna and lid:** slide the antenna into the slot inside the lid, or stick it underneath. Plug it in and press the lid
   straight down, with no wire under its edges or posts.
7. **Strap:** over one wing, down through its slot, under the case, and up through the other slot.

The lid has a flexible tab over the calibration button and a small hole over the reset button for a paper clip. The LED
shows through a hole in the tab.

Everything unplugs, so the board and battery can be used elsewhere without desoldering.

## Changing the model

Install [BOSL2](https://github.com/BelfrySCAD/BOSL2) in OpenSCAD's library folder, open `toe_pedal.scad`, and change the
settings in the Customizer. A recent OpenSCAD is needed (used here: 2026.10.11). To export the parts from the command line:

```sh
for p in base lid support; do
  openscad --backend=manifold -D "part=\"$p\"" -o print/toe_pedal_$p.3mf toe_pedal.scad
done
```

These are the ones most likely to need adjusting:

| Setting | What | Now |
|---|---|---|
| `usb_fit_x`, `usb_fit` | Clearance around the USB-C socket, sideways, and up and down | 1.0, 0.5 mm |
| `snap` | How far the catches overlap the wall. More holds better but closes harder; in PLA, much over 0.4 may crack a catch | 0.35 mm |
| `batt` | Battery size, protection board included | 20 × 32 × 5 mm |
| `support_batt` | Room for the battery, from the switch wall to the support | 34.5 mm |
| `button_gap` | Gap between the lid's tab and the button. If the tab held the button down, the pedal would forget its Bluetooth devices after 5 s | 0.6 mm |

## What was checked

This is the third version. Earlier prints had a tight USB opening, a lid that didn't stay on, and the battery under the
board, where it didn't fit.

- **Checked on the computer:** the parts don't overlap, everything goes in straight from above, and the lid holds the board
  in place.
- **Not checked:** the wires (the model doesn't include them all), and how much the case reduces the antenna's range.
