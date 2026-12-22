# Third-party material

The [MIT licence](LICENSE) covers this project's own code, documentation and case design. It doesn't cover the following,
which belong to others and keep their own terms:

| What | Where | From | Terms |
|---|---|---|---|
| Debugger and USB code of the USB chip firmware | `usb-bridge/free-dap/` | [free-dap](https://github.com/ataradov/free-dap) by Alex Taradov, commit `49a30aa`, with changes marked "Toe pedal". Parts of `usb-bridge/src/` are based on it too, as their headers say | BSD 3-Clause, in [its LICENSE](usb-bridge/free-dap/LICENSE) |
| Chip headers | `usb-bridge/free-dap/include/` | Microchip | Apache-2.0, in each file |
| Processor core headers | `usb-bridge/free-dap/include/core_cm*.h` | ARM | In each file |
| Original USB chip firmware | `usb-bridge/backup-stock-firmware/*.bin` | Seeed Studio | **No licence found.** Read from a board and kept only so that others can restore theirs. All rights stay with Seeed; it will be removed if they ask |
| 3D model of the board | `3d-printed-case/ref/` | Seeed Studio's STEP file, and an STL made from it | **No licence found.** For previews only; the printed parts don't contain it |

Needed to build, but not included: Nordic's nRF Connect SDK, Seeed's board files (Apache-2.0) and the BOSL2 library for
OpenSCAD (BSD 2-Clause). A firmware you build contains Nordic's Bluetooth controller, whose licence allows it only on
Nordic chips.

The USB chip firmware uses Seeed's USB vendor and product IDs (`2886:0068`), so that existing tools still recognise the
board's debugger. That's meant for your own board: don't sell or hand out devices with them.

Toe Pedal is a hobby project and isn't connected with Seeed Studio, Nordic Semiconductor, Apple or Ableton.
