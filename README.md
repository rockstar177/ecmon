# ecmon — EC monitor for Lenovo G580

English | [Русский](README.ru.md)

A small C tool that polls the embedded controller (EC) through `ec_sys` and highlights
changing registers in real time. The repository also documents the EC RAM layout and the
Fn-key handling, recovered from hardware behaviour and from analysis of the EC firmware.

## Hardware

| | |
|---|---|
| Model | Lenovo G580, type 20150 |
| Board | Compal LA-7981P (QIWG5) rev 1.0 |
| Chipset | Intel HM76 |
| CPU | Socket G2: stock Pentium B960; tested with i7-2670QM (Sandy Bridge, 45 W) |
| BIOS | Insyde 5ECN31WW (v2.01) |
| EC | ENE KB9012QF (8051 core, 128 KiB internal flash) |
| Battery | Smart Battery on a dedicated EC SMBus (address 0x0B) |
| Card reader | Realtek RTS5129 (USB 0bda:0129, vendor class, `rtsx_usb`) — not bootable from BIOS |

Other KB9012-based IdeaPads may use a similar but **not identical** layout.

## Build and run

```sh
cmake -B build && cmake --build build
sudo modprobe ec_sys          # read-only, write_support is not needed
sudo ./build/ecmon
```

ecmon only reads `/sys/kernel/debug/ec/ec0/io`; it never writes to the EC.

## EC RAM map (ACPI EC space, 0x00–0xFF)

Status: **✔** verified on hardware, **~** likely, **?** hypothesis.

### System and input

| Offset | Bit | Meaning | Status |
|---|---|---|---|
| 0x01 | — | VPC data port: value of the last VPC read/write (brightness level, `camera_power`, `fan_mode`) | ✔ |
| 0x0B | — | Unknown; read by the volume key handler, **not** affected by mute | ? |
| 0x0C | 4 | Webcam power (Fn+Esc) | ✔ |
| 0x0C | 3 | Unknown; set/cleared by a host-command handler, not by `camera_power`, rfkill or `fan_mode` | ? |
| 0xA3 | 0–2 | OS type set by BIOS: 3 = Windows 7 or newer (Linux too) | ✔ |
| 0xA3 | 7 | AC adapter present | ✔ |
| 0xA5 | 1 | Power event pulse | ✔ |
| 0xB8 | 1 | Lid closed | ✔ |
| 0xB9 | — | Brightness level, 0…15 (ACPI-controlled; EC's own limit is 10) | ✔ |
| 0xBB | 0 | Wi-Fi enabled | ✔ |
| 0xBB | 1 | Bluetooth enabled (`rfkill` ideapad_bluetooth; JBT1 not populated) | ✔ |
| 0xBF | 0 | AC adapter present (duplicate) | ✔ |

### Thermal and fan

| Offset | Bit | Meaning | Status |
|---|---|---|---|
| 0x06 | — | Fan tachometer, probably RPM/100; automatic curve tops out at 40–42, physical max 47–48 (holds last value or garbage while stopped) | ✔ |
| 0xAE | — | Performance limit: 00 on AC, 0C–0F on battery, 01 at 90 °C (battery limit takes priority) | ✔ |
| 0xAF | 0 | Thermal throttling: set at 90 °C, cleared below ~88 °C | ✔ |
| 0xAB | 3 | 0 while a dust-cleaning fan cycle runs, 1 otherwise | ✔ |
| 0xB0 | — | CPU temperature, °C | ✔ |
| 0xB3 | — | Board/skin temperature, °C (probably EMC1403); lags CPU by minutes | ✔ |

Fan hysteresis: stops at ~41 °C, starts at 52–54 °C. Fan curve measured under `stress -c 8` on AC:

| CPU, °C | 65 | 70 | 75 | 80 | 85 | 90+ |
|---|---|---|---|---|---|---|
| 0x06 | 21–24 | 29–30 | 33 | 35 | 37 | 40–42 (max) |

`fan_mode` (`/sys/bus/platform/devices/VPC2004:00/fan_mode`): reading always returns 5; writing
1, 2 or 4 starts the same ~2-minute dust-cleaning cycle (fan pulses 47 → 18 → 6 → 47 every
~11 s regardless of temperature), after which the EC returns to the automatic curve. No mode
raises the automatic maximum.

With the i7-2670QM (45 W) the stock cooler saturates: the fan sits at maximum and the CPU
holds 92–95 °C with the 90 °C throttle active.

### Battery (mirror of SBS registers)

| Offset | Size | Meaning | Status |
|---|---|---|---|
| 0xC0 | bit 2 | EC battery-low flag | ✔ |
| 0xC1 | 1 | State: 02 charging / 01 discharging / 00 no data | ✔ |
| 0xC2 | 2 LE | Remaining capacity, mAh | ✔ |
| 0xC6 | 2 LE | Voltage, mV | ✔ |
| 0xCC | 2 LE | Full charge capacity, mAh | ✔ |
| 0xCE | 1 | Charge, % | ✔ |
| 0xD0 | 2 LE, signed | Current, mA | ✔ |
| 0xD2 | 2 LE, signed | Average current, mA | ✔ |
| 0xD4 | 1 | Battery discharge power, W (≈ V × I, truncated; 0 on AC) | ✔ |
| 0xD5 | 1 | Voltage, 0.1 V | ✔ |
| 0xD7 | 1 | Battery temperature, °C | ✔ |
| 0xDE | bit 6 | Discharging | ✔ |
| 0xDF | bit 1 | SBS alarm: RemainingCapacity | ✔ |
| 0xF0 | bit 1 | Set on AC plug-in | ~ |
| 0xF0 | bit 6 | Set 1–2 s after AC plug-in, cleared on unplug | ~ |

With a worn pack under ~5 A load, a weak cell group hits its limit and the gauge collapses
in one step (observed: 94 % → 7 %, 2855 → 203 mAh at 3.13 V/cell), setting 0xC0 bit 2 and
0xDF bit 1 at the same moment.

On AC plug-in the EC re-reads the pack: for 0.2–0.5 s 0xD5 reads 255, 0xD7 reads 0 and
0xDE/0xDF read 0xFF (SMBus no-response). Ignore these transients.

Constantly changing housekeeping registers (filtered in ecmon):
0xD6, 0xDA/0xDB (counter pair), 0xDC, 0xF1.

## Fn keys

The EC handles Fn combinations itself and reports them to the host in one of two ways:

* a **PS/2 scancode** (set 2), as if an ordinary key had been pressed;
* a **VPC event**: a 16-bit mask read by the `ideapad-laptop` driver. Bit numbers match
  the driver's event table.

The firmware's key event type is 2 = press, 1 = release, 0 = Fn released; actions fire on press.

| Code | Key | Action | Status |
|---|---|---|---|
| 0xB6 / 0xB7 | Fn+↑ / Fn+↓ | Brightness ±1 (0xB9); `KEY_BRIGHTNESSUP/DOWN` via ACPI Video Bus | ✔ |
| 0xB8 / 0xB9 | Fn+← / Fn+→ | Scancode Volume Down / Up (E0 21 / E0 32), make+break sent together, EC auto-repeat | ✔ |
| 0xBA | Fn+Esc | Webcam: GPIO + 0x0C bit 4, VPC bit 7 (`KEY_CAMERA`) | ✔ |
| 0xBB | Fn+F1 | Scancode Sleep (E0 3F) | ✔ |
| 0xBC | Fn+F2 | Panel backlight on/off, VPC bit 2 (no input event) | ✔ |
| 0xBD | Fn+F3 | OS type 3: emulates Win+P, **Win is held until Fn is released**; otherwise VPC bit 6 (`KEY_SWITCHVIDEOMODE`) | ✔ |
| 0xBE | Fn+F4 | VPC bit 11 → `KEY_F16` | ✔ |
| 0xBF | Fn+F5 | Toggles wireless; VPC bit 13 → `KEY_RFKILL` | ✔ |
| 0xC0 | Fn+F6 | Touchpad off/on: GPIO + scancodes E0 07 / E0 0F (atkbd `d8`/`d9`, unmapped in Linux), VPC bit 5 | ✔ |
| 0xC1 | Fn+F7 | Sets an internal flag on release; no icon on the key, no input or ACPI event — unused on G580 | ✔ |
| 0x77 | Fn+F8 | Mapped to code 0x77; no icon, no event observed | ~ |
| — | Fn+F9…F12 | Play/Pause, Stop, Previous, Next (Fn layer of the keyboard matrix, not hotkey handlers) | ✔ |
| — | Novo button | VPC → `KEY_PROG1` (scan 0x10) | ✔ |

Because Fn+F3 holds Win while Fn is down, any key pressed in that window reaches the
desktop with Super (e.g. Super+Volume), and Cinnamon's Super+P display menu grabs the
keyboard until Esc.

## Method

* Registers: polling `ec_sys` while performing an action (plugging AC, closing the lid,
  pressing an Fn key, running a stress test) and watching what changes.
* EC firmware: disassembled in Ghidra (8051) for interoperability purposes. The ACPI EC RAM
  is mapped to XDATA `0xF400 + offset`. **No firmware image or decompiled code is included
  in this repository** — only the facts needed to talk to the EC.

SHA-256 of the EC image the analysis is based on, so you can compare with your own dump:

```
54a67e1f53472dd50f476249ddf29478d337b01da3bb0ecda2530ce090ed7614  (131072 bytes)
```

## Contributing

Reports from other BIOS/EC revisions and related models (N580, P580, Z580) are especially
welcome. If something doesn't match, open an issue with an ecmon log.

## License

ecmon is licensed under GPL-3.0-or-later. Lenovo and ENE firmware is not distributed here.
Lenovo, IdeaPad, ENE and Compal are trademarks of their respective owners; they are used
only to identify the hardware.
