# Seeed's original USB chip firmware

What the SAMD11 on the XIAO nRF54LM20A V1.0 had before the pedal's firmware replaced it: Seeed's debugger and serial
port, without MIDI. Read from the author's board with a Raspberry Pi on 2026-12-22, as described in
[USB MIDI](../../docs/usb-midi.md#3-back-up-seeeds-firmware).

| File | What it is |
|---|---|
| `xiao-nrf54lm20a-v1.0-samd11-flash.bin` | The whole program memory: 16,384 bytes from address 0. **This is the one to restore** |
| `xiao-nrf54lm20a-v1.0-samd11-user-row.bin` | The chip's settings (user row): 64 bytes from address 0x804000. For reference only |

- The firmware shows up over USB as "Seeed Studio XIAO nRF54LM20A CMSIS-DAP", `2886:0068`, release 1.00.
- It was read twice and both copies were identical.
- **Don't write the user row.** Flashing doesn't change it, so there's nothing to restore, and wrong values can
  write-protect the chip or change how it starts.
- **It belongs to Seeed Studio**, not to this project, and isn't covered by its licence. No licence for it was found. It's
  here only so that you can restore a board, and will be removed if Seeed asks.
- **If you have your own backup, prefer it:** your board may have come with another version.

SHA-256, to check that the files are intact (`shasum -a 256 -c SHA256SUMS`): see [SHA256SUMS](SHA256SUMS).

## Restoring it

**Not tried yet.** Wire the Raspberry Pi as in [USB MIDI](../../docs/usb-midi.md#2-wire-it). On the Mac, from the
repository's folder:

```sh
scp usb-bridge/rpi.cfg usb-bridge/backup-stock-firmware/xiao-nrf54lm20a-v1.0-samd11-flash.bin <user>@<pi>:usb-bridge/
```

On the Pi:

```sh
cd ~/usb-bridge && sudo openocd -f rpi.cfg -c "init; reset halt" -c "flash write_image erase xiao-nrf54lm20a-v1.0-samd11-flash.bin 0 bin" -c "verify_image xiao-nrf54lm20a-v1.0-samd11-flash.bin 0 bin" -c "reset run; shutdown"
```

It must print `verified`. The pedal then works over Bluetooth only, and USB is a debugger and serial port again.
