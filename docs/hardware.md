# Hardware

What you need to tap into the panel bus, and what's already known about the plug, the levels and the wiring. Everything measured on unit 2 (DEL 18/21/24 Plus).

## The panel cable

A short 4-wire cable with **the same plug on both ends**:

- **Main board side:** plugs into a pin header (socket) on the main board.
- **Panel side:** plugs straight onto the edge of the panel's PCB. There is no connector on the panel at all, just contact pads on the board edge.

A plug that mates with both a header and a bare PCB edge is the giveaway: this is a **RAST 2.5** connector, the standard German/European appliance makers agreed on for exactly this ("direct" mating on the PCB edge, "indirect" via a header). It's insulation displacement (IDC): the wires are pressed into blades, which is why you see two slots per wire on the back of the plug. The hook on the side locks into the PCB.

| Property | Value |
|---|---|
| System | RAST 2.5, IDC, direct + indirect mating |
| Positions | 4 |
| Pitch | 2.5 mm (measured 7.47 mm across 4 pads = 2.49 mm) |
| Pads on the panel PCB | ~1.64 mm wide, ~0.85 mm gap |
| Wire | 22–24 AWG range typical for RAST 2.5 IDC |
| Coding | 5 coding positions on the plug, pattern `N-X-X-N-N` (2 of 5 cut away), notch in the panel PCB between GND and SCL. See below |

*Table 1: Panel connector. RAST 2.5 is confirmed by the pitch, the exact part number isn't known yet*

Makers of RAST 2.5 IDC plugs include TE (AMP DUOPLUG 2.5, MONOPLUG 2.5), Molex, Lumberg (3517 series, card edge) and Stocko. The main board side takes a RAST 2.5 tab header.

### Building a Y-cable

The easiest way that doesn't touch the original: **get a second panel cable** (spare part, or from a dead unit like I did) and cut into that one. IDC plugs can be re-made with new wire too, but you need the right housing and ideally the matching press tool.

## Pinout

Pads on the back of the panel PCB, read left to right:

| Pad | Signal | Level |
|---|---|---|
| 1 | SDA | 5 V idle |
| 2 | +5 V | 5 V |
| 3 | GND | |
| 4 | SCL | 5 V idle |

*Table 2: Pinout, back of the panel, left to right*

Note that SDA and SCL sit on the *outside* and the supply in the middle. If you wire a tap by colour or position, double-check with a meter: 5 V on SDA or SCL of an ESP32 is the quickest way to kill it.

### Coding

You can't plug it in the wrong way round on either end:

- **Panel:** the plug goes on at 90°, and turned around it doesn't fit with the panel in its housing. The PCB edge has a notch between GND and SCL.
- **Main board:** the plug has 5 coding positions, 2 of them cut away. With the header mounted so the wires point to the right, the pattern reads top to bottom:

```
N
X   <- cut away
X   <- cut away
N
N
```
*Coding as seen on the main board, wires facing right. N = notch present, X = cut away*

When buying a RAST 2.5 plug for a Y-cable, this coding has to match, otherwise it won't go into the main board header.

## Levels

| Measurement | Value |
|---|---|
| SDA / SCL idle level | 5 V |
| Panel supply | 5 V |
| Panel GND to protective earth | 0.16 V |

*Table 3: Measured levels, unit idle*

The pull-ups are on the main board. 0.16 V to earth means GND isn't on a phase, but it doesn't prove the low-voltage supply is isolated. **Isolate your tap anyway.**

## ESP32 tap

| Part | Why |
|---|---|
| ESP32 (e.g. ESP32-C3 / S3) | Any variant copes with a 16 kHz bus |
| ISO1540 | Isolation and 5 V ↔ 3.3 V in both directions, ready for writing later |
| 2 × 10 kΩ | Pull-ups on the ESP32 side (the heater side already has them) |
| 100 nF + 1 µF per side | Decoupling for the ISO1540 |
| Separate 5 V USB supply | Powers the ESP32. **Never from the panel's 5 V**, see [fault-analysis.md](fault-analysis.md) |

*Table 4: Parts*

```
 Heater (panel cable)            ISO1540              ESP32
 5V ──────────────────────── VCC1      VCC2 ─────── 3V3
 GND ─────────────────────── GND1      GND2 ─────── GND (own PSU)
 SDA ─────────────────────── SDA1      SDA2 ──┬──── GPIO
 SCL ─────────────────────── SCL1      SCL2 ──┼──┬─ GPIO
                                              10k 10k → 3V3
```
*Side 1 goes to the heater: its low level is only ~0.8 V, which the 5 V bus (threshold ~1.5 V) still reads as low, but the ESP32 (threshold ~0.8 V) might not. Check the datasheet.*

The ISO1540's heater side draws ~3–4 mA from the panel's 5 V, far less than the panel itself.

## Prototype: XIAO ESP32-S3 + TXS0102

My first prototype trades the isolator for parts that are easier to get hold of:

| Part | Note |
|---|---|
| Seeed XIAO ESP32-S3 | Dual core, so WiFi and the bus interrupts don't fight. Bus on D4 = GPIO5 (SDA), D5 = GPIO6 (SCL). PlatformIO env `xiao_readonly` / `xiao_readwrite` |
| TXS0102 | 2-channel auto-direction level shifter, 3.3 V ↔ 5 V. Has 10 kΩ pull-ups on both sides built in, so no extra resistors |
| Resin-cast 230 V → 5 V module | Powers the XIAO. These modules are isolated, so the XIAO only shares GND with the heater's low-voltage side |

*Table 5: Prototype parts*

```
 Heater (panel cable)         TXS0102              XIAO ESP32-S3
 5V ───────────────────────── VCCB      VCCA ───────── 3V3
 GND ──────────────────────── GND  ─────────────────── GND
 SDA ──────────────────────── B1        A1 ─────────── D4 (GPIO5)
 SCL ──────────────────────── B2        A2 ─────────── D5 (GPIO6)
                                        OE ─────────── 3V3
 230 V module 5V ─────────────────────────────────────── 5V
```
*VCCA must be ≤ VCCB: 3.3 V on the A side, 5 V on the B side.*

Things to keep in mind:

1. **Power VCCB from the heater's 5 V, not from your own 5 V module.** Then the shifter is dead when the heater is off, and its B-side pull-ups can't feed 5 V into an unpowered main board. The load on the heater's supply is negligible (two 10 kΩ pull-ups, µA quiescent).
2. **No isolation.** The XIAO's GND is the heater's low-voltage GND. That's fine *if* the heater's low-voltage side is isolated from mains, which isn't proven yet (0.16 V to earth only rules out a phase). Check the resistance between panel GND and protective earth with the heater switched off: ~0 Ω means the low-voltage side is deliberately earthed.
3. **Don't plug USB into the XIAO while it's connected to the heater** until point 2 is settled. A laptop on its charger brings its own earth along. Flash it on the bench, debug over WiFi.
4. **The TXS0102 is not an I²C-specific part.** It detects the direction by itself and speeds up edges with one-shots. With I²C that usually works, but TI suggests the TCA9306/PCA9306 (passive FET translator, made for I²C) for open-drain buses. If you see odd glitches or a rising CRC error count, swap it for one of those or a pair of BSS138.
5. **The 230 V module is mains wiring.** I tap the fused, RCD-protected terminals inside the unit, so the module lives in the housing (cutting the housing is worse). Done by someone qualified, and:
   - **Make sure it's really 230 V.** The DEL runs on 400 V three-phase, often *without* a neutral. Between two phases there are 400 V, which kills a 230 V module, in the worst case with fire. Measure L–N before connecting anything.
   - **The neutral is often cut off at the unit** even when a 5-wire cable is installed, because the DEL itself doesn't need it. It has to be reconnected at both ends, and in the distribution board it must land on the N of **the same RCD** that protects the heater circuit. Check afterwards: L–N 230 V, N–PE ~0 V, and press the RCD's test button.
   - **Never use protective earth instead of neutral.** The module's current would then return via PE and bypass the RCD. Depending on how much the module draws, the RCD either trips, or worse, it doesn't and PE carries operating current permanently. Not allowed, and it eats into the RCD's margin so it trips later for no obvious reason.
   - Mount it firmly, away from the heating block and anything that carries water, with the low-voltage wiring kept apart from the mains side.
   - Check the module's rated ambient temperature, it sits next to an 18–24 kW heater.

## Sources

- [TE: RAST connectors](https://te.com/en/products/connectors/pcb-connectors/wire-to-board-connectors/intersection/rast-connectors.html)
- [Molex: RAST 2.5 connector system](https://www.molex.com/en-us/products/connectors/wire-to-board-connectors/rast-connectors)
- [TME: Lumberg 3517 card edge connectors](https://www.tme.eu/en/details/3517-04-k01m12/other-connectors/lumberg/3517-04-k01m12/)
