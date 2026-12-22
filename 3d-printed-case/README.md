# Toe pedal enclosure

Case for the toe pedal: XIAO nRF54LM20A Sense on a printed support at the USB-C end, a LiPo (502030,
250 mAh) flat on the floor at the switch end with its JST-PH connections on top of it, a slide power
switch, the 2.4 GHz FPC antenna in the lid, strap slots for a strap up to 25 mm wide, snap-fit lid. Outside:
38 × 56.3 × 16.6 mm including the strap wings (the body is 24 × 56.3). Printed in PLA (Bambu PLA Basic) on a Bambu Lab P2S.

- `toe_pedal.scad`: the model. Every dimension is a setting at the top, grouped in the OpenSCAD Customizer.
- `print/`: base, lid and board support, as 3MF (for Bambu Studio) and STL. The lid is already flipped
  top-down for printing.
- `archive/`: the model as printed on 2026-12-21, with the battery under the board.
- `preview/`: renders with your board's model (from its STEP), battery, switch and cables inside.
- `ref/`: your board's STEP (`xiao_nrf54lm20a_sense.step`) and the STL made from it for the previews and
  checks, by `checks/board_stl.py`.

## Version 2: after the first print

| First print | Now |
|---|---|
| USB-C opening too narrow (drilled out) | 0.5 mm clearance per side instead of 0.25, and a chamfer outside |
| Too tight; lid needed tape | 10 mm longer cable bay with both JST pairs side by side on its floor; the case was also designed around the older nRF52840 board, whose PCB is 0.21 mm thinner, so the lid's pegs pressed 0.2 mm into yours. Now designed and checked around your board's own model |
| Lid didn't stay put, even empty | Two catches per side near the corners, where the walls are stiffest, instead of one mid-wall, overlapping 0.35 mm (PLA: stiffer and more brittle than PETG), with a gentle lead-in and a 45° holding face; longer lid lip (3.6 mm) |
| Board tilted up at the far end | Spacer frame: the board rests flat 2.5 mm above the battery (was 1.2 mm on foam), over an open window for the BAT pads' solder joints and a slot where the lead leaves |
| No room for the antenna | A slot inside the lid (2.6 mm thick now), entered from below at the switch end |

## Version 3: battery at the switch end

Version 2 had the battery under the board, on the USB-C side of a small stop on the floor. In practice it
only fits at the switch end. Now:

- the battery lies at the switch end, and a U-shaped support stands on the floor under the board;
- the small ridge on the floor stays (4.9 x 1.2 x 3 mm, 20 mm from the switch wall): it helps hold the
  battery. The support starts 14 mm beyond it. Put 3 mm foam on the rest of the floor under the battery, so
  the pouch doesn't rest on the ridge's edge alone;
- the USB-C opening is 1 mm wider (10.9 mm), after the second print still needed drilling.

## Printing (Bambu Lab P2S, 0.4 mm nozzle, Bambu PLA Basic)

Start from Bambu Studio's system presets for this printer and filament, on the textured PEI plate, then
change these in the process settings:

| Setting | Value | Why |
|---|---|---|
| Layer height | 0.16 mm (first layer 0.2) | finer steps on the catches' 45° faces and the 0.8 mm antenna slot |
| Wall loops | 4 | the 1.6 mm walls and the lid's lip and posts print as solid perimeters: stronger catches |
| Top / bottom shell layers | 5 / 5 | the lid's skins above and below the antenna slot print solid |
| Sparse infill | 25 %, gyroid | only the thicker parts have any |
| Supports | off | nothing needs them |
| Thick bridges (if your version has it) | off | keeps the antenna slot 0.8 mm tall |
| X-Y hole / contour compensation | 0 | the clearances are in the model |
| Elephant foot compensation | 0.15 mm (default) | |
| Seam | aligned | keeps the seam in one line, off the catches' faces |
| Brim | none | everything sits flat on the plate |

Keep each part as it comes: the base upright, the lid top-down, the support upright. Don't
let Bambu Studio auto-orient them.

Sliced with these settings in `print/sliced/`: `toe_pedal_support.gcode.3mf` (the support alone, 5 min)
and `toe_pedal_case.gcode.3mf` (base, lid and support, 40 min). The presets are in `print/sliced/presets/`:
Bambu's P2S 0.4 nozzle, 0.16 mm High Quality and PLA Basic, merged, with the changes above.

## Layout

- Switch end: the battery flat on the floor under the switch, both plugged JST-PH pairs on top of it.
- USB-C end: the support on the floor, its open side toward the battery, and the board on it. The BAT pads'
  solder joints and lead hang free between its legs. It leaves 34.5 mm for the battery and its wires.
- Lid: the antenna, in its slot or stuck to the underside. `preview/support.png` shows the inside.

## Settings to check

Board coordinates: origin at the PCB centre, +Y toward USB-C, +X to the right, seen from above. Board
positions come from its STEP.

| Setting | What | Now |
|---|---|---|
| `usb_fit_x`, `usb_fit` | USB-C opening clearance per side: sideways, up and down | 1.0, 0.5 mm |
| `snap` | How far the catches overlap the wall (more holds harder, but closes harder; in PLA, much over 0.4 risks cracking a catch) | 0.35 mm |
| `support_batt` | Room for the battery, from the switch wall to the support | 34.5 mm |
| `antenna` | Antenna width, length, thickness | 9 × 37 × 0.25 mm |
| `batt` | Battery, with the protection board under the yellow tape in its length | 20 × 32 × 5 mm |
| `jst` | The plugged JST-PH pair: length, width, height | 14 × 6.5 × 4.6 mm |
| `button_gap` | Nub to button at rest: if the nub holds the button, the pedal forgets its pairings after 5 s | 0.6 mm |

Render from the command line:

```sh
OS=/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD
for p in base lid support; do
  $OS --backend=manifold -D "part=\"$p\"" -o print/toe_pedal_$p.3mf toe_pedal.scad
done
```

## Wiring

- On the XIAO: a short JST-PH lead (the half that mates with the battery's plug) on its BAT+ and BAT− pads
  underneath. Solder the wires so they leave the pads flat along the board, toward the far end (away from
  USB-C): they leave between the support's legs. 3 to 4 cm is enough.
- The switch cable: a JST-PH 2-pin extension cable with its red wire cut and both ends soldered to the slide
  switch, on the middle pin and one outer pin. It plugs between the battery and the XIAO's lead, so neither
  of them is cut. About 6 cm from plug to plug. Check that it keeps + on + before plugging anything in.
- The switch must be on for the battery to charge over USB-C: off disconnects the battery.
- The antenna's cable: about 3 cm from where it leaves the lid to the U.FL connector, so keep its slack.

## Assembly

1. Switch: flange flat against the inside of its wall, lever through the slot, glued at both ends of the
   flange. Keep glue off the lever, and off the flange's back where the lid's tabs press.
2. Battery flat on the floor at the switch end, label up, its wires toward the USB-C end.
3. Support on the floor at the USB-C end, open side toward the battery.
4. Board on the support, USB-C receptacle in its opening, its lead out between the legs.
5. Plug battery, switch cable and XIAO's lead together; lay both pairs flat on the battery, side by side.
6. Antenna cable onto the U.FL connector; lid on, straight down, no wire under its posts or edges.

Strap: over a wing, down through its slot, under the case, up through the other slot.

## Reusing the XIAO or the battery elsewhere

Nothing needs desoldering: unplug both JST pairs and the antenna, and lift the parts out. The switch cable
stays.

- JST-PH has no standard polarity. Check with a multimeter before plugging the battery into another board.
- Other firmware means flashing this project's again afterwards: expect to calibrate the pedal and pair it
  over Bluetooth again.

## Checks

From `~/embedded/enclosures`:

```sh
for p in base lid support; do
  cad stl dfm toe-pedal/print/toe_pedal_$p.stl --technology fdm --material pla --layer-height 0.16 --nozzle 0.4
done
python3 checks/interference.py toe
```

- Print check (text-to-cad): base, lid and support OK in PLA. Left as warnings: the roofs of the switch slot
  (5.7 mm) and antenna slot (9.6 mm), both fine as bridges.
- Interference: no two parts share volume except where they're joined; support, board and lid go in straight
  down; the lid holds the board and the board holds the support within 0.3 mm. `--planted` still fails.
- Not checked: the wires (not modelled), the switch glue, the antenna's range in the case.
