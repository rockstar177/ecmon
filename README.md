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
| Card reader | Realtek RTS5129 (USB 0bda:0129, vendor class, `rtsx_usb`) — not bootable from BIOS directly; PLoP Boot Manager 5 does not help either (it sees no USB disks on this chipset at all) |

Other KB9012-based IdeaPads may use a similar but **not identical** layout.

## Build and run

```sh
cmake -B build && cmake --build build
sudo modprobe ec_sys          # read-only, write_support is not needed
sudo ./build/ecmon
sudo ./build/ecmon -q #— watch only the AC adapter bit at 50 Hz (for DC jack bounce tests).
```

ecmon only reads `/sys/kernel/debug/ec/ec0/io`; it never writes to the EC.

## EC RAM map (ACPI EC space, 0x00–0xFF)

Status: **✔** verified on hardware, **~** likely, **?** hypothesis, **D** taken from the vendor DSDT, not yet verified.
ACPI names are the field names Lenovo uses in the DSDT (`EmbeddedControl` regions and the memory-mapped EC window at `0xFF000800`).

### System and input

| Offset | Bit | ACPI name | Meaning | Status |
|---|---|---|---|---|
| 0x00 | — | `VCMD` | VPC command register | D |
| 0x01 | — | `VDAT` | VPC data port: value of the last VPC read/write (brightness level, `camera_power`, `fan_mode`) | ✔ |
| 0x02 | — | `VSTA` | VPC status register | D |
| 0x0B | 0–7 | `HYMS` `HDME` `HGMF` `SWCS` `IPEN` `DCRC` `CREC` `SGCR` | Platform/graphics flags; **not** mute. Becomes 0x05 (bits 0 and 2) for ~7 s after an HDMI monitor is plugged in or unplugged (VGA not tested), then 0 | ~ |
| 0x0C | 3 | `CMEX` | Webcam present (1 with the camera installed) | ~ |
| 0x0C | 4 | `CMON` | Webcam power (Fn+Esc) | ✔ |
| 0x12–0x1B | — | `FUSL`…`DAVH` | Battery-related info, filled when a pack is inserted (0x18 `FMVL` = 0x10 with the stock pack — probably pack firmware, not EC) | ~ |
| 0xA3 | 0–2 | `OSTY` | OS type written by BIOS: 0 XP, 1 Vista/unknown, 2 Linux (`_OSI("Linux")`), 3 Windows 7 — Linux gets 3 by default | ✔ |
| 0xA3 | 7 | `ADPT` | AC adapter present | ✔ |
| 0xA5 | 1 | `AOAC` | Power event pulse | ✔ |
| 0xB8 | 1 | `LIDF` | Lid closed | ✔ |
| 0xB9 | — | `BRTS` | Brightness level, 0…15 (ACPI-controlled; EC's own limit is 10) | ✔ |
| 0xBB | 0 | `WLAT` | Wi-Fi enabled | ✔ |
| 0xBB | 1 | `BTAT` | Bluetooth enabled (`rfkill` ideapad_bluetooth; JBT1 not populated) | ✔ |
| 0xBB | 2 / 3 | `WLEX` / `BTEX` | Mini-PCIe WLAN card present: both 1 with the card (0x1F), both 0 without it (0x13). `BTEX` follows the card, not a separate BT module (the slot can host a Wi-Fi+BT combo card) | ✔ |
| 0xBF | 0 | `BPU0` | Battery present and not charging: 1 on battery or on AC with a full pack, 0 while charging or with no pack | ~ |
| 0xBF | 4 | `BOS0` | Set when a battery is inserted | ✔ |

### Thermal and fan

| Offset | Bit | ACPI name | Meaning | Status |
|---|---|---|---|---|
| 0x06 | — | `ERPM` | Fan speed, probably RPM/100; automatic curve tops out at 40–42, physical max 47–48 (holds last value or garbage while stopped) | ✔ |
| 0xAB | 3 | `INIT` | 0 while a dust-cleaning fan cycle runs, 1 otherwise | ✔ |
| 0xAE | 0–3 | `PCVL` | Performance limit, copied to `_PPC`: 00 on AC; on battery starts at 0F and, at low load, steps down to 00 every ~3.3 s; 01 at 90 °C (battery limit takes priority) | ✔ |
| 0xAF | 0 | `TTHM` | Thermal throttling: set at 90 °C, cleared below ~88 °C | ✔ |
| 0xB0 | — | `CTMP` | CPU temperature, °C | ✔ |
| 0xB4 | — | `SKTC` | Idles at 0x23 (35); during the ~7 s HDMI hot-plug window it counts up to ~0x3A and snaps back — does not behave like a temperature | ? |
| 0xB3 | — | `SKTB` | Board/skin temperature, °C (probably EMC1403); lags CPU by minutes | ✔ |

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

| Offset | Size | ACPI name | Meaning | Status |
|---|---|---|---|---|
| 0xBE | bits 0, 4 | `BOL0`, `BCC0` | Battery present: 0x00 without a pack, 0x11 with it | ✔ |
| 0xC0 | bit 2 | `BAL0` | EC battery-low flag | ✔ |
| 0xC0 | bit 0 | `BTY0` | Battery detected (blinks every ~30 s while the EC polls an empty slot) | ✔ |
| 0xC0 | bits 4–6 | `BMF0` | Manufacturer: 1 Sanyo, 2 Sony, 3 LG, 4 Panasonic, 5 Samsung, 6 CPT, 7 Simplo (stock pack: 1) | ✔ |
| 0xC1 | 1 | `BST0` | State: 02 charging / 01 discharging / 00 no data | ✔ |
| 0xC2 | 2 LE | `BRC0` | Remaining capacity, mAh | ✔ |
| 0xC4 | 2 LE | `BSN0` | Serial number | ✔ |
| 0xC6 | 2 LE | `BPV0` | Voltage, mV | ✔ |
| 0xC8 | 2 LE | `BDV0` | Design voltage, mV (stock pack: 10800) | ✔ |
| 0xCA | 2 LE | `BDC0` | Design capacity, mAh (stock pack: 3888) | ✔ |
| 0xCC | 2 LE | `BFC0` | Full charge capacity, mAh | ✔ |
| 0xCE | 1 | `GAU0` | Charge, % | ✔ |
| 0xCF | 1 | `CYC0` | Cycle count | ✔ |
| 0xD0 | 2 LE, signed | `BPC0` | Current, mA | ✔ |
| 0xD2 | 2 LE, signed | `BAC0` | Average current, mA | ✔ |
| 0xD4 | 1 | `BTW0` | Battery discharge power, W (≈ V × I, truncated; 0 on AC) | ✔ |
| 0xD5 | 1 | `BVL0` | Voltage, 0.1 V | ✔ |
| 0xD7 | 1 | `BAT0` | Battery temperature, °C | ✔ |
| 0xD8 | 2 LE | `BCG0` | Probably the charging current requested by the pack, mA (stock pack: 157 — matches the slow 90–230 mA charge) | ? |
| 0xDA–0xDC | 1 each | `BCT0` `BCI0` `BCM0` | Charge-related, constantly changing | D |
| 0xDE | 2 LE | `BSSB` | SBS BatteryStatus: bit 6 discharging, bit 7 initialized, bit 9 (0xDF bit 1) RemainingCapacity alarm | ✔ |
| 0xE3–0xEA | 2 LE each | `BCV1`…`BCV4` | Cell voltages, mV — always 0 with the stock Sanyo PABAS0241231 pack (EC does not get them from this pack) | ✔ |
| 0xF6 | 2 LE | `BACV` | Charging voltage, mV (stock pack: 12600 = 3 × 4.2 V) | ✔ |
| 0xF8 | 1 | `BDN0` | Pack identification byte (stock pack: 0x44) | ~ |
| 0xF0 | bit 1 | — | Set on AC when the pack is full (seen at 100 %, never at 20–30 %) (not in DSDT) | ~ |
| 0xF0 | bit 6 | — | Cleared for ~2 s after each AC plug-in, 1 otherwise (charger settling) (not in DSDT) | ~ |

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
| 0xBD | Fn+F3 | OS type 3: emulates Win+P, **Win is held until Fn is released**; otherwise VPC bit 6 (`KEY_SWITCHVIDEOMODE`) — booting with `acpi_osi=Linux` should give OS type 2 (untested) | ✔ |
| 0xBE | Fn+F4 | VPC bit 11 → `KEY_F16` | ✔ |
| 0xBF | Fn+F5 | Toggles wireless; VPC bit 13 → `KEY_RFKILL` | ✔ |
| 0xC0 | Fn+F6 | Touchpad off/on: GPIO + scancodes E0 07 / E0 0F (atkbd `d8`/`d9`, unmapped in Linux), VPC bit 5 | ✔ |
| 0xC1 | Fn+F7 | Sets an internal flag on release; no icon on the key (checked), no input or ACPI event — unused on G580 | ✔ |
| 0x77 | Fn+F8 | Mapped to code 0x77; no icon on the key (checked), no event observed — unused on G580 | ✔ |
| — | Fn+F9…F12 | Play/Pause, Stop, Previous, Next (Fn layer of the keyboard matrix, not hotkey handlers) | ✔ |
| — | Novo button | VPC → `KEY_PROG1` (scan 0x10) | ✔ |

Because Fn+F3 holds Win while Fn is down, any key pressed in that window reaches the
desktop with Super (e.g. Super+Volume), and Cinnamon's Super+P display menu grabs the
keyboard until Esc.

## EC query events (`_Qxx`)

From the vendor DSDT — what each SCI event from the EC does.

| Event | Action |
|---|---|
| `_Q11` / `_Q12` | Brightness down / up (notify the display, then `VPC2004`) |
| `_Q1C` | Display switch |
| `_Q1D` | `PCVL` changed → update `_PPC` |
| `_Q25`, `_Q55` | Battery information changed |
| `_Q37` / `_Q38` | AC adapter connected / disconnected |
| `_Q44` | VPC event for `ideapad-laptop` |
| `_Q60`, `_Q65` | Wi-Fi / Bluetooth power (GPIO 34/55, `B_ON`/`B_OF`) |
| `_Q67` / `_Q68` | Limit CPU to ~70 % of max P-state / restore |

## Method

* Registers: polling `ec_sys` while performing an action (plugging AC, closing the lid,
  pressing an Fn key, running a stress test) and watching what changes.
* ACPI: field names and `_Qxx` events from the vendor DSDT (`acpidump`, `iasl -d`). The DSDT itself is not included.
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
