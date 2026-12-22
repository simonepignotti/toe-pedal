# Using the XIAO expansion board as a no-solder clip

How to reach the SAMD11's debug pads on the back of a XIAO nRF54LM20A **without header pins**, using the spring contacts
of Seeed's XIAO expansion board. It replaces the soldering in
[Debugging with a Raspberry Pi 4](debug-with-raspberry-pi.md); the commands are in that guide.

**Status:** tested on 2026-12-22 with a XIAO nRF54LM20A V1.0, and it works. Still do the checks below each time: the
board can sit slightly differently.

## How it works

The expansion board has four spring contacts between its XIAO sockets. They normally touch a plugged-in XIAO's nRF54
debug pads. A XIAO without header pins can slide, so it can be offset until the springs touch the SAMD11's pads:

| Spring | Touches on the XIAO | What to do |
|---|---|---|
| SWCLK | SWCLK2 | Leave bare |
| SWDIO | SWDIO2 | Leave bare |
| RESET | RST2 (SAMD11 reset) | Leave bare |
| **GND** | **3V3** | **Insulate: contact can short the 3.3 V supply** |

The expansion board only passes signals through. **Never power it:** no USB cable, no battery, battery switch OFF.

## What you need

- The expansion board and a clothespin or small clamp
- 2 female-to-female Dupont wires, or 3 to use the RESET button
- A short USB cable from the Pi to the XIAO
- Kapton tape and a small piece of thin plastic
- A non-conductive spacer of about 2.5 mm (plastic or stacked card)
- A multimeter

## Assemble it, with everything unpowered

1. Check that the SWCLK and SWDIO springs are as far apart as SWCLK2 and SWDIO2. Both look like 2.54 mm, but compare
   the real boards.
2. Insulate GND: two layers of Kapton over the XIAO's 3V3 pad, plus the plastic over the GND spring. A spring tip can
   pierce thin tape. Don't cover the other three contacts.
3. Put the spacer on the sockets. The springs are probably set for a XIAO raised by its header strip; without it the
   board sits lower and could press them too far.
4. Place the XIAO, and check that nothing else metal touches its back, especially the battery pads.
5. Clamp over the springs, with card between the clamp and the XIAO's components. The springs should compress, but not
   bottom out.

## Wire it

Use the **left column** of the header at the right side of the expansion board, labelled SWD:

| SWD header, top to bottom | Connect to |
|---|---|
| 1: SWDCLK | Pi pin 22 (GPIO25) |
| 2: SWDIO | Pi pin 18 (GPIO24) |
| 3: 3V3 | Nothing |
| 4: GND | Nothing, or Pi pin 20 to use the RESET button |

- Don't use the right column. It has 5 V on it when powered.
- If the XIAO only fits the other way round, so that SWCLK touches SWDIO2, swap the two wires at the Pi and check the
  other two contacts again.
- Plug the **XIAO's own USB-C into a USB port on the Pi**, last, after the checks below.

**Why no GND wire:** SWD needs both boards to share a ground, and the USB cable already joins the Pi's ground to the
XIAO's. If the XIAO is powered from anything else, connect Pi pin 20 directly to the XIAO's GND.

## Check before applying power

Repeat this every time the XIAO is repositioned:

| Measure between | Expect |
|---|---|
| SWD header GND and the XIAO's 3V3 edge pad | **No beep**, also while wiggling the clamp |
| The XIAO's 3V3 and GND | No steady beep; a brief one is capacitors charging |
| RESET spring and SWD header GND | Beep only while RESET is pressed |

**If the first one beeps, don't plug anything in.**

Then follow the guide from [Identify the chip](debug-with-raspberry-pi.md#4-identify-the-chip). Only write to the
SAMD11 once the identify command has given `0x0bc11477` several times in a row and two backups match.

If results are inconsistent, check the contact first, then try a shorter USB cable, then add the GND wire.

## The RESET button (optional)

With the header's GND wired to Pi pin 20, the expansion board's RESET button should restart the SAMD11. You probably
won't need it: replugging the XIAO's USB does the same.

It can help if the chip doesn't answer because its firmware has taken over the debug pins:

1. Hold RESET.
2. Start the identify command on the Pi.
3. Release RESET straight away.
4. If it fails, retry with slightly different timing.

Never press RESET during a backup or flash.

## Other ways without soldering

| Option | Notes |
|---|---|
| Spring-loaded PCB test clip | Best if you'll do this often. Match the pad spacing |
| 2-pin header held on with a clothespin | What the [Seeed forum post](https://forum.seeedstudio.com/t/how-to-unbrick-a-dead-xiao-nrf54l15-lm20a/295684) does |
| PCB holder with probe arms | Works for any board, but expensive for one job |
| Loose pogo pins in a drilled or printed holder | Cheap if you can make the holder |
| Two Dupont pins held by hand | Fine for identifying the chip, risky for writing |

If contact slips during a write, the SAMD11's firmware is left incomplete and the USB port stops working. You can
normally reconnect to the same pads and flash again.
