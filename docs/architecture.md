# Architecture

How the pedal works inside, for anyone who wants to change it.

- [Hardware](#hardware)
- [From foot to MIDI value](#from-foot-to-midi-value)
- [Freeze and pickup](#freeze-and-pickup)
- [Where values go](#where-values-go)
- [Who can connect over Bluetooth](#who-can-connect-over-bluetooth)
- [The line to the USB chip](#the-line-to-the-usb-chip)
- [Messages for settings and status](#messages-for-settings-and-status)
- [Threads](#threads)
- [Source files](#source-files)

## Hardware

Everything electronic is on one board, a Seeed XIAO nRF54LM20A Sense V1.0. Two of its chips run firmware from this
repository:

```mermaid
flowchart LR
    BAT["LiPo battery"] --- PMIC
    ANT(("antenna")) --- NRF

    subgraph board["XIAO nRF54LM20A Sense V1.0"]
        IMU["LSM6DS3TR-C<br/>accelerometer and gyro"]
        NRF["<b>nRF54LM20A</b><br/>pedal firmware (src/)"]
        SAM["<b>SAMD11</b><br/>USB chip firmware (usb-bridge/)"]
        PMIC["nPM1300<br/>power and charging"]
        UI["button, RGB LED"]
        USB["USB-C"]
    end

    IMU -->|"I2C, 416 samples/s"| NRF
    PMIC -->|"I2C, battery voltage"| NRF
    UI --- NRF
    NRF <-->|"serial line: console and MIDI"| SAM
    SAM -->|"debug lines: flashing"| NRF
    SAM <-->|"USB data"| USB
    USB -->|"5 V"| PMIC
```

The nRF54LM20A has USB of its own, but on the V1.0 board those pins aren't connected: USB data reaches only the SAMD11.
That's why USB MIDI needs firmware on both chips. With Seeed's original SAMD11 firmware, everything except USB MIDI works.

## From foot to MIDI value

Each motion sample goes through these steps, 416 times a second:

```mermaid
flowchart TD
    A["Accelerometer and gyro<br/><i>imu.c</i>"] --> B["Foot angle: the gyro follows quick movement,<br/>gravity corrects its drift<br/><i>tilt.c</i>"]
    B --> C["Position between rest (0) and toes up (1),<br/>from the calibration<br/><i>tilt.c</i>"]
    C --> D["Dead zones, curve, smoothing,<br/>steps of 0 to 127<br/><i>pedal_core.c</i>"]
    A --> E["Swivel detection: turning about the vertical<br/><i>pedal_core.c</i>"]
    D --> F{"Frozen, picking up,<br/>or swivel in progress?<br/><i>pedal_core.c</i>"}
    E --> F
    F -->|no| G["Follow the foot"]
    F -->|yes| H["Hold the value"]
    G --> I["Send if it changed<br/><i>midi_out.c</i>"]
    H --> I
```

- **Any mounting angle:** calibration records which way gravity points at rest and with the toes up. The axis at right
  angles to both is the one the foot turns about, and only rotation about it moves the value.
- **Stomps and steps:** the accelerometer is ignored while it reads far from 1 g, so impacts don't throw the angle off.
- **A still foot sends nothing:** the value must move by at least 0.75 of a step before it changes.

## Freeze and pickup

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Following
    Following --> Holding: turns sideways fast
    Holding --> Frozen: comes back in time
    Holding --> Following: doesn't come back within 0.8 s
    Frozen --> PickingUp: swivel, foot is elsewhere
    Frozen --> Following: swivel, foot is close or pickup is off
    PickingUp --> Following: foot reaches the value, or swivel again

    Following: Following the foot
    Holding: Swivel in progress, value held
    Frozen: Frozen
    PickingUp: Waiting for the foot
```

The frozen value is the one from 100 ms before the swivel began, because the toes tend to lift as they turn. The button on
the settings page, channel 16 note 1 and `pedal freeze` freeze and unfreeze the same way as a swivel.

## Where values go

```mermaid
flowchart LR
    V["New value"] --> Q{"Computer<br/>on USB?"}
    Q -->|no| BT["Every connected<br/>Bluetooth device"]
    Q -->|yes| B{"Send to both<br/>turned on?"}
    B -->|no| U["USB only"]
    B -->|yes| UB["USB and every<br/>Bluetooth device"]
```

- Each connection keeps track of whether it still needs the current value. A busy one gets the newest value when it's free,
  so delay doesn't build up and a slow device doesn't hold up the others.
- A connection that has just come up gets the current value right away.
- "On USB" means a computer is using the pedal's USB MIDI port, not just that there's power.

## Who can connect over Bluetooth

```mermaid
stateDiagram-v2
    Open: Any device can connect
    Paired: Only paired devices can connect
    Closed: Nobody can connect

    [*] --> Open
    Open --> Paired: one connected
    Paired --> Open: made visible (2 minutes), or none connected
    Paired --> Closed: two connected
    Closed --> Paired: one disconnects
    Open --> Closed: two connected
```

"Only paired devices" uses the radio's accept list: it answers no one else, and what it sends out has no name. The radio can
hold eight devices, which is why the pedal remembers eight. If one device is connected and no other is paired, nobody can
connect until the pedal is made visible.

Encryption and pairing are asked for at each connection but not required.

## The line to the USB chip

Console text and MIDI share one serial line at 115200 baud. Text is ASCII, so bytes with the top bit set are free:

| Byte | Meaning |
|---|---|
| `00` to `7F` | Console text |
| `80` to `8F` | High half of a MIDI byte |
| `90` to `9F` | Low half of a MIDI byte |
| `A0` | USB chip to pedal, 10 times a second: no computer |
| `A1` | USB chip to pedal, 10 times a second: a computer is using USB MIDI |

```mermaid
sequenceDiagram
    participant P as Pedal (nRF54)
    participant U as USB chip (SAMD11)
    participant C as Computer
    U->>P: A1 (computer is there)
    P->>U: 8B 90 80 9B 84 90
    Note over P,U: controller 11, value 64: B0 0B 40
    U->>C: USB MIDI message
    C--xU: cable pulled
    Note over P,U: no A1 for 350 ms
    P->>P: switch to Bluetooth
```

It's defined in [serial_link.h](../src/serial_link.h), which both firmwares use.

## Messages for settings and status

The settings page talks to the pedal with SysEx, over USB or Bluetooth. All messages start with `F0 7D 54 50` ("TP" under
the MIDI ID for non-commercial use) and fit in one Bluetooth packet. The full format is in
[remote_proto.h](../src/remote_proto.h):

| To the pedal | From the pedal |
|---|---|
| Get everything, set one setting, reset settings | Settings with their ranges, battery |
| Watch: send live status for 3 s | Status 20 times a second, and anything that changes |
| Calibrate, freeze | |
| Disconnect all or one, forget one, make visible | Bluetooth devices with names, and who can connect |

**Finding the pedal:** the page asks each MIDI port "who are you?" with MIDI's standard Identity Request. The pedal answers
with maker `7D`, family "TP" and model 1, and says in the last byte whether the answer went out over Bluetooth (1) or USB
(2). Port names only decide who is asked first.

## Threads

| Thread | Priority | Work |
|---|---|---|
| `main` | 0 | Woken by each motion sample: angle, value, sending, status messages, LEDs, button |
| `usb_midi_tx` | 5 | Writes MIDI to the serial line, which takes about 0.5 ms per value, so `main` doesn't wait |
| `battery_tid` | lowest | Reads the power chip every 2 s |
| `sysworkq` | cooperative | Bluetooth device list, pairing, advertising, saving settings, MIDI coming in over USB |
| Bluetooth threads | from Zephyr | Radio and Bluetooth stack; MIDI coming in over Bluetooth |
| `shell_uart` | low | Serial console |

Requests from other threads, such as calibrate or freeze, set a flag that `main` picks up. [Firmware
statistics](firmware-stats.md) shows how much time and memory each takes.

## Source files

```mermaid
flowchart TD
    main["main.c<br/>main loop, LEDs, button"]
    main --> imu["imu.c<br/>motion sensor"]
    main --> core["pedal_core.c, tilt.c<br/>foot to value"]
    main --> out["midi_out.c<br/>choice of connection"]
    main --> remote["remote.c, remote_proto.c<br/>settings page, channel 16 notes"]
    main --> battery["battery.c, battery_gauge.c<br/>battery level"]
    out --> ble["ble_midi.c<br/>Bluetooth MIDI"]
    out --> usb["usb_midi.c<br/>line to the USB chip"]
    ble --> rx["midi_rx.c<br/>parses incoming MIDI"]
    usb --> rx
    rx --> remote
    remote --> params["params.c<br/>settings and their ranges"]
    remote --> hosts["ble_hosts.c, host_table.c<br/>pairing, device list, visibility"]
    shell["shell.c<br/>serial console"] --> params
    shell --> hosts
    params --> config["config.c<br/>stored settings"]
```

| Folder | Contents |
|---|---|
| `src/` | The pedal's firmware, for the nRF54LM20A, on Zephyr and the nRF Connect SDK |
| `boards/`, `dts/`, `prj.conf` | Which hardware it uses and how Zephyr is configured |
| `usb-bridge/` | The USB chip's firmware, for the SAMD11, and a backup of the original |
| `tools/` | Settings page, flashing, console, statistics, and the Mac app that reconnects |
| `tests/host/` | Tests that run on a computer, without the board |
| `3d-printed-case/` | The case |

`tilt.c`, `pedal_core.c`, `midi_rx.c`, `midi_out.c`, `params.c`, `remote_proto.c`, `host_table.c` and `battery_gauge.c`
don't use Zephyr, so the tests can run them on a computer.
