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

## Sources

- [TE: RAST connectors](https://te.com/en/products/connectors/pcb-connectors/wire-to-board-connectors/intersection/rast-connectors.html)
- [Molex: RAST 2.5 connector system](https://www.molex.com/en-us/products/connectors/wire-to-board-connectors/rast-connectors)
- [TME: Lumberg 3517 card edge connectors](https://www.tme.eu/en/details/3517-04-k01m12/other-connectors/lumberg/3517-04-k01m12/)
