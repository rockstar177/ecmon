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
sudo ./build/ecmon            # full map, changes highlighted, 5 Hz
sudo ./build/ecmon -q         # watch only the AC adapter bit at 50 Hz (for DC jack bounce tests)
sudo ./build/ecmon -q 0x0c    # watch one byte, print every change (1 kHz)
```

ecmon only reads `/sys/kernel/debug/ec/ec0/io`; it never writes to the EC.

Every EC access costs 0.1–0.2 ms per byte on this EC, so a full 256-byte read takes about
0.1 s of busy-waiting in the kernel. The `-q` modes read a single byte with `pread()` and
stay at ~0.3 % CPU.

## EC RAM map (ACPI EC space, 0x00–0xFF)

Status: **✔** verified on hardware, **~** likely, **?** hypothesis, **D** taken from the vendor DSDT, not yet verified.
ACPI names are the field names Lenovo uses in the DSDT (`EmbeddedControl` regions and the memory-mapped EC window at `0xFF000800`).

### System and input

| Offset | Bit | ACPI name | Meaning | Status |
|---|---|---|---|---|
| 0x00 | — | `VCMD` | VPC command register: the host writes a command code, the EC clears it to 0 when done (< 1 ms) — see [VPC interface](#vpc-interface) | ✔ |
| 0x01 | — | `VDAT` | VPC data port: argument of a write command / result of a read command | ✔ |
| 0x02 | — | `VSTA` | VPC status register | D |
| 0x0B | 0–7 | `HYMS` `HDME` `HGMF` `SWCS` `IPEN` `DCRC` `CREC` `SGCR` | Discrete-GPU power state on a switchable-graphics board: 0x05 (bit 0 HYMS + bit 2 HGMF, edge order HGMF→HYMS) while the dGPU is powered/awake, 0x00 while it sits in runtime-PM DynOff. The dGPU is normally parked at 0x00 and wakes transiently (→0x05 for ~6–11 s, then autosuspends → 0x00) on external-monitor (HDMI or VGA) hot-plug and ~5.5–7 s after S3 resume; forcing it awake via runtime PM (`echo on > /sys/bus/pci/devices/0000:01:00.0/power/control`, or vga_switcheroo) holds 0x05 until it autosuspends again. Independent of the internal LVDS panel — pulses identically with the lid cable unplugged. **UMA** (no dGPU in lspci): pinned at 0x05. Bits 0,2,3,4 are read by per-bit consumers in the firmware (masks 1/4/8/0x10 → HYMS/HGMF/SWCS/IPEN) | ✔ |
| 0x0C | 3 | `CMEX` | Webcam presence, sensed over the LVDS/lid cable: 1 with the camera installed; booting with the lid cable unplugged (external monitor only) drops it to 0 (0x0C = 0x10), confirming the camera and its USB ride the lid cable. Independent of CMON power — bit 4 stays 1 here | ✔ |
| 0x0C | 4 | `CMON` | Webcam power, toggled by the EC on Fn+Esc: 1 on (0x0C = 0x38), 0 off (0x28). When off, the camera (USB 04f2:b2e2) really drops off the bus and re-enumerates with a new device number when switched on. Blind power-enable: still toggles 0x10↔0x00 on Fn+Esc with no camera installed (independent of CMEX) | ✔ |
| 0x0C | 5 | — | Normally 1 (after cold boot, warm reboot and S3); seen 0 once in one session until the first suspend, cause unknown | ? |
| 0x12–0x1B | — | `FUSL`…`DAVH` | Battery-related info, filled when a pack is inserted (0x18 `FMVL` = 0x10 with the stock pack — probably pack firmware, not EC) | ~ |
| 0xA3 | 0–2 | `OSTY` | OS type written by BIOS: 0 XP, 1 Vista/unknown, 2 Linux (`_OSI("Linux")`), 3 Windows 7 — Linux gets 3 by default, `acpi_osi=Linux` on the kernel command line gives 2 (0xA3 = 0x82 on AC); the value survives S3 (3 cycles checked) | ✔ |
| 0xA3 | 7 | `ADPT` | AC adapter present | ✔ |
| 0xA4 | 5 | — | Normally 1 (0xA4 = 0xE0); seen 0 (0xC0) once in the same session as 0x0C bit 5, cause unknown | ? |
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
| 0xAF | 4–7 | — | 0 after a cold boot, 0xF0 after a warm reboot, cleared again by the first resume from S3 | ? |
| 0xB0 | — | `CTMP` | CPU temperature, °C; reads 0 for the first 5–7 s after resume from S3 | ✔ |
| 0xB4 | — | `SKTC` | Idles at 0x23 (35); tracks the 0x0B = 0x05 window one-for-one (dGPU awake — hot-plug, S3 resume, or a forced runtime-PM wake): counts up from 0x23 while 0x0B = 0x05 and snaps back to 0x23 exactly at the 0x05→0x00 edge, confirmed over repeated dGPU power cycles — does not behave like a temperature | ? |
| 0xB3 | — | `SKTB` | Board/skin temperature, °C (probably EMC1403); lags CPU by minutes | ✔ |

Fan hysteresis: stops at ~41 °C, starts at 52–54 °C. Fan curve measured under `stress -c 8` on AC:

| CPU, °C | 65 | 70 | 75 | 80 | 85 | 90+ |
|---|---|---|---|---|---|---|
| 0x06 | 21–24 | 29–30 | 33 | 35 | 37 | 40–42 (max) |

`fan_mode` (`/sys/bus/platform/devices/VPC2004:00/fan_mode`): reading always returns 5; writing
1, 2 or 4 starts the same ~2-minute dust-cleaning cycle (fan pulses 47 → 18 → 6 → 47 every
~11 s regardless of temperature), after which the EC returns to the automatic curve. No mode
raises the automatic maximum.

After resume from S3 the fan value can be stale or out of range (seen: 82, above the
physical maximum) until the next change.

With the i7-2670QM (45 W) the stock cooler saturates: the fan sits at maximum and the CPU
holds 92–95 °C with the 90 °C throttle active.

### SMBus host interface (to the Smart Battery)

The EC reaches the Smart Battery (SMBus address 0x0B) through a standard ACPI
"SMBus controller in EC" block (DSDT region `ERAM`). The host writes the slave
address to `SMAD`, the command to `SMCM` and the protocol to `SMPR`; the EC runs
the transaction and returns the result in `SMD0`. Reading these registers needs
no battery driver; *driving* a transaction needs EC writes (`ec_sys
write_support=1`) and care — the EC and the kernel SBS driver share the one bus,
so don't poke it while `sbs`/`sbshc` is bound to the pack.

| Offset | Size | ACPI name | Meaning | Status |
|---|---|---|---|---|
| 0x60 | 1 | `SMPR` | SMBus protocol / transaction type | D |
| 0x61 | 1 | `SMST` | SMBus status (0 = done, else error) | D |
| 0x62 | 1 | `SMAD` | slave address (battery = 0x0B) | D |
| 0x63 | 1 | `SMCM` | SMBus command / register code | D |
| 0x64 | 32 | `SMD0` | data block (word or block result) | D |
| 0x84 | 1 | `BCNT` | block byte count | D |
| 0x85 | 3 | `SMAA` | SMBus alarm address | D |

This is the path to data the mirror does not carry: the stock pack reports 0 for
`BCV1…BCV4`, but the pack's own gauge still holds the per-cell voltages and
`ManufacturerAccess` registers, readable here by command code — useful when
re-celling a pack.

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
| 0xE3–0xEA | 2 LE each | `BCV1`…`BCV4` | Cell voltages, mV — always 0 with the stock Sanyo PABAS0241231 pack (EC does not get them from this pack); the real per-cell voltages live in the pack gauge's `ManufacturerData` 0x23 — see [Pack gauge, read directly](#pack-gauge-read-directly) | ✔ |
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

## Pack gauge, read directly

The EC mirror above never carries the per-cell voltages (`BCV1…BCV4` read 0) and exposes
nothing about the gauge itself. The pack's own Smart Battery gauge holds both. These were
read off the pack's SMBus on the bench with an STM32F405 running
[serprog-f405](https://github.com/rockstar177/serprog-f405) wired to the battery connector
contacts — without the laptop or the EC in the loop. The same registers can also be reached
by driving the EC's SMBus controller (above), but reading the pack directly keeps the kernel
SBS driver off the bus.

Gauge-reported identity of the stock pack:

| SBS reg | Field | Value |
|---|---|---|
| 0x20 | ManufacturerName | `SANYO` |
| 0x21 | DeviceName | `L11S6Y01` |
| 0x22 | DeviceChemistry | `LION` |
| 0x1B | ManufactureDate | 2012-04-03 (this unit) |
| 0x1C | SerialNumber | 1990 (this unit) |
| 0x1A | SpecificationInfo | `0x0031` → SBS 1.1 with PEC, revision 1 |
| 0x15 / 0xF6 | ChargingVoltage | 12600 mV = 3 × 4.2 V |

So the pack is **3S** (three series cell groups; "6-cell" = 3S2P), not 4S — the mirror's
fourth slot (`BCV4`) is unused.

**The per-cell voltages live in `ManufacturerData` (0x23), not at the bq20z8x cell
registers 0x3C–0x3F** (those NACK on this gauge). The 0x23 block is returned as a count byte
followed by N data bytes; the three cell-group voltages are little-endian words at byte
offsets 6, 8 and 10:

| 0x23 byte offset | Field |
|---|---|
| 6 | cell group 1, mV |
| 8 | cell group 2, mV |
| 10 | cell group 3, mV |

On the worn stock sample (3888 mAh design, 3035 mAh full charge → 78 % health, 1400 cycles)
the three groups read 3617 / 3616 / 3615 mV — balanced within 2 mV and summing to the pack
voltage at 0x09. `MaxError` (0x0C) read 0 % and `BatteryStatus` (0x16) `0x00C0` (initialized,
discharging, no error).

The exact gauge IC part number is still open: `SANYO` names the pack assembler, and pinning
the controller needs its `ManufacturerAccess` device type (write `0x0001` to 0x00, then read
it back) — an SMBus write, out of scope for the read-only paths here.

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
| 0xBA | Fn+Esc | Webcam power: the EC switches it itself (0x0C bit 4, camera leaves the USB bus), then reports `_Q44`, VPC bit 7 (`KEY_CAMERA`) | ✔ |
| 0xBB | Fn+F1 | Scancode Sleep (E0 3F) | ✔ |
| 0xBC | Fn+F2 | Panel backlight on/off, switched by the EC itself; reports `_Q44`, VPC bit 2, which `ideapad-laptop` ignores here (no `0x18` read, no input event) | ✔ |
| 0xBD | Fn+F3 | OS type 3: emulates Win+P, **Win is held until Fn is released**. OS type 2 (`acpi_osi=Linux`): `_Q1C`, VPC bit 6 → `KEY_SWITCHVIDEOMODE` (scan 06) on "Ideapad extra buttons", press and release together, nothing held | ✔ |
| 0xBE | Fn+F4 | VPC bit 11 → `KEY_F16` | ✔ |
| 0xBF | Fn+F5 | Toggles wireless; VPC bit 13 → `KEY_RFKILL` | ✔ |
| 0xC0 | Fn+F6 | Touchpad off/on: GPIO + scancodes E0 07 / E0 0F (atkbd `d8`/`d9`, unmapped in Linux), `_Q44`, VPC bit 5; state readable with VPC command `0x1B` | ✔ |
| 0xC1 | Fn+F7 | Sets an internal flag on release; no icon on the key (checked), no input or ACPI event — unused on G580 | ✔ |
| 0x77 | Fn+F8 | Mapped to code 0x77; no icon on the key (checked), no event observed — unused on G580 | ✔ |
| — | Fn+F9…F12 | Play/Pause, Stop, Previous, Next (Fn layer of the keyboard matrix, not hotkey handlers) | ✔ |
| — | Novo button | VPC → `KEY_PROG1` (scan 0x10) | ✔ |

Because Fn+F3 holds Win while Fn is down, any key pressed in that window reaches the
desktop with Super (e.g. Super+Volume), and Cinnamon's Super+P display menu grabs the
keyboard until Esc.

## VPC interface

`ideapad-laptop` talks to the EC through two bytes of EC RAM, using ACPI methods
`VPCR`/`VPCW` of device `VPC2004`. Sequences as captured on the wire (see Method):

* **read:** write the command code to `VCMD` (0x00) → poll `VCMD` until it reads 0 → read
  the result from `VDAT` (0x01);
* **write:** write the value to `VDAT` first, then the command code to `VCMD` → poll
  `VCMD` until 0.

The EC finishes a command in under 1 ms, so `VCMD` is already 0 on the very first poll and
can't be observed from user space by polling.

| Code | Name in the driver | Seen on G580 |
|---|---|---|
| 0x10 | `R_VPC1` | Event mask, low byte (table below) |
| 0x1A | `R_VPC2` | Event mask, high byte — always 0 in the tests |
| 0x12 | `R_BL` | Always returns 0x0A — brightness is handled by ACPI video, not by the EC |
| 0x1B | `R_TOUCHPAD` | Touchpad state, 0/1, flips on Fn+F6 |
| 0x1D | `R_CAMERA` | Camera state (`camera_power`) |
| 0x1E | `W_CAMERA` | Accepted and acknowledged, but **does nothing** on 5ECN31WW — the camera can only be switched with Fn+Esc |
| 0x2B | `R_FAN` | `fan_mode` read, returns 0x05 |
| 0x22 | `W_FAN` | `fan_mode` write, starts the dust-cleaning cycle |

VPC1 bits observed for each key (one `_Qxx` event, then the driver reads `0x10` and `0x1A`):

| Bit | Mask | Key | EC event | What happens |
|---|---|---|---|---|
| 2 | 0x04 | Fn+F2 | `_Q44` | Backlight toggled by the EC; driver does nothing |
| 4 | 0x10 | Fn+↑ / Fn+↓ | `_Q11` / `_Q12` | Driver also reads `0x12` (always 0x0A) |
| 5 | 0x20 | Fn+F6 | `_Q44` | Driver reads `0x1B` (touchpad state) |
| 6 | 0x40 | Fn+F3 (OS type 2) | `_Q1C` | `KEY_SWITCHVIDEOMODE` |
| 7 | 0x80 | Fn+Esc | `_Q44` | `KEY_CAMERA`; power already switched by the EC |

Occasionally the EC raises SCI_EVT but the query returns 0x00 (empty queue); harmless.

## EC query events (`_Qxx`)

From the vendor DSDT — what each SCI event from the EC does.

| Event | Action |
|---|---|
| `_Q11` / `_Q12` | Brightness down / up (notify the display, then `VPC2004`) |
| `_Q1C` | Display switch — Fn+F3 with OS type 2, then VPC bit 6 |
| `_Q1D` | `PCVL` changed → update `_PPC` |
| `_Q25`, `_Q55` | Battery information changed |
| `_Q37` / `_Q38` | AC adapter connected / disconnected |
| `_Q44` | VPC event for `ideapad-laptop` — Fn+Esc, Fn+F2, Fn+F6 |
| `_Q60`, `_Q65` | Wi-Fi / Bluetooth power (GPIO 34/55, `B_ON`/`B_OF`) |
| `_Q67` / `_Q68` | Limit CPU to ~70 % of max P-state / restore |

## Method

* Registers: polling `ec_sys` while performing an action (plugging AC, closing the lid,
  pressing an Fn key, running a stress test) and watching what changes.
* EC protocol: the kernel's EC driver can log every byte exchanged with the EC through
  dynamic debug. This is how the VPC commands and `_Qxx` events above were captured:

  ```sh
  sudo sh -c "echo 'file ec.c +p' > /sys/kernel/debug/dynamic_debug/control"
  sudo dmesg -C
  sudo dmesg -w | grep --line-buffered EC_ | tee action.log   # one action per log
  sudo sh -c "echo 'file ec.c -p' > /sys/kernel/debug/dynamic_debug/control"
  ```

  `EC_SC(W) = 0x80/0x81` are EC read/write commands (followed by address and data),
  `0x84` is an event query (the next `EC_DATA(R)` is the `_Qxx` number). Don't run ecmon at
  the same time — its own reads flood the log.
* Suspend: ecmon timestamps use `CLOCK_BOOTTIME`, so time spent in S3 shows up as a jump
  in the log (`CLOCK_MONOTONIC` would stop). Flags that the EC sets on entry to S3 and
  clears on exit are still invisible from user space.
* Cold boot vs warm reboot vs S3: full dumps (`sudo xxd /sys/kernel/debug/ec/ec0/io > x.txt`)
  compared with `diff`.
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
