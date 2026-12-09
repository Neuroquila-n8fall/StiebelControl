# Capture log

Captures 01–07 were taken on 2026-12-08 on my first DEL 18/21/24 Plus, 08 onwards on 2026-12-09 on its identical replacement ("unit 2") (jumpered to 18 kW, 55 °C max, except where noted), with an original Saleae Logic at 4 MS/s or more.

**Channel mapping differs:** captures 01, 08 and 09 were recorded with SCL on channel 0 and SDA on channel 1. Captures 02–07 and 10 onwards have SDA on channel 0 and SCL on channel 1.

```bash
python3 tools/decode.py captures/01-connect-sequence.csv --sda 1 --scl 0
python3 tools/decode.py captures/02-setpoint-dial-43-45.csv --sda 0 --scl 1
```

Captures 01 and 08 onwards are `.sal` files. 02–07 are Logic 2 raw CSV exports (every transition with a timestamp), which hold the same digital data.

| # | File | What I did | What it showed |
|---|---|---|---|
| 01 | `01-connect-sequence` | Plugged in the panel | Start-up sequence, see [protocol.md](protocol.md#start-up-sequence) |
| 02 | `02-setpoint-dial-43-45` | Turned the dial from 42.5 to 45 °C | Setpoint command `0042`. Panel is `0x28` |
| 03 | `03-presets-dial-save-eco` | Pressed 1 (38 °C), 2 (55 °C), 1, dial to 45 °C, long press 1, eco ×3 | Presets `0019`/`001A`, saving a preset, eco `0006`/`0007` |
| 04 | `04-hot-water-flow` | 42.5 °C, hot water at low flow, then fully open | Outlet temp, inlet temp, flow, power, state |
| 05 | `05-eco-full-flow-crash` | Tap fully open, eco 80 → 70 → 60 | Power at 100%. **Crash at eco 60**, see [fault-analysis.md](fault-analysis.md) |
| 06 | `06-eco3-low-flow` | Eco 60 already set, low flow (~3 l/min) | No crash, clean bus. The eco change itself happened before the capture |
| 07 | `07-55c-eco2-crash-on-tap-close` | 55 °C, full flow, switch to eco 70, close tap | Eco change fine. **Crash right after the tap closed** |
| 08 | `08-unit2-startup-no-panel` | Unit 2, panel unplugged, breaker on | Board starts addressing the bus ~3.2 s after power-on, nobody answers |
| 09 | `09-unit2-running-no-panel` | Unit 2, panel unplugged, idle for 2 minutes | Board keeps trying forever: 11 messages × 4 attempts every ~3.1 s |
| 10 | `10-unit2-startup-with-panel` | Unit 2, panel attached, breaker on (cold boot) | Same protocol as unit 1. New: `0014` = 21 once at boot, `004C` = 60.0 instead of 55.0 |
| 11 | `11-unit2-dial-min-preset2` | Dial from 42.5 down to the minimum, up to the maximum, long press 2 at 60, back to 42.5 | Min 20.0 / max 60.0 confirmed, preset 2 `001A`, new panel flag `0021` at the minimum |
| 12 | `12-unit2-50c-power-cycle` | Setpoint 50 °C, breaker off for ~11 s, back on | Board keeps the setpoint (50.0) across the power cycle, `0005`/`0018` stay 43.0 |
| 13 | `13-unit2-eco-cycle-full-flow` | 50 °C, tap fully open, eco off → 1 → 2 → 3 → off, tap closed | No crash. `0006` = eco on/off, flow limits 7.0 / 6.0 l/min confirmed, new ID `0051` |

*Table 1: Captures*

## Notes per capture

### 02: Setpoint dial

```
31.4244  00 E3 28 00 42 15 AE F8   panel: 43.0
31.4382  00 E3 20 00 00 01 AE DB   board: active setpoint 43.0
31.9777  00 E3 28 00 42 15 B8 FA   panel: 44.0
32.5310  00 E3 28 00 42 15 C2 D3   panel: 45.0
```
*One frame per dial detent. The board follows within ~14 ms.*

### 03: Presets and eco

The first dial detent jumped from 38.0 to 39.5. I turned it fast, so several detents probably went out as one frame.

### 04: Hot water

| Phase | Flow `000F` | Power `0010` | Outlet `000E` | Inlet `000D` |
|---|---|---|---|---|
| Idle | 0 | 0 | 23.5 | 20.4 |
| Low flow | 3.0–3.6 | 41–53 | rises to 41.7 | falls towards 5.5 |
| Fully open | 4.2–4.7 | 72–79 | dips to 35.8, recovers to 43.2 | 5.5–6.5 |
| Closed | 0 | 0 | | |

*Table 2: Live values while water flows*

`000D` at 20.4 °C while idle is just the sensor sitting at room temperature. Once water flows, it drops to mains water temperature, which is why I read it as the inlet sensor.

### 06 and 07: No crash vs. crash

Eco 60 at low flow ran fine. In 07 the eco change at full flow went through without any trouble, and the unit crashed a few hundred milliseconds after the tap was closed instead.

### 08 and 09: No panel

The main board runs perfectly fine without the panel, so what does it do on the bus?

1. Before the breaker is switched on, both lines sit low. After power-on they go high with nothing but the Logic attached, so **the pull-ups are on the main board.**
2. ~3.2 s after power-on, the board starts sending the general call address `00`. Nobody ACKs it, so it aborts after the address byte. Not a single data byte goes out.
3. It never gives up. Every ~3.1 s it runs through a burst of ~44 attempts:

```
20 20 40 | 100 | 40 30 30 | 80 | 10 30 20 | 60 | ...   (ms between attempts)
```
*One message = 1 attempt + 3 retries, 10–40 ms apart (10 ms steps). 11 messages per cycle = 44 attempts.*

The 11 messages and the ~3 s cycle match the cyclic broadcast seen with the panel attached (`0000, 0004, 0005, 000D, 000F, 0010, 0015, 0016, 0018, 0021, 0022`). Occasionally a burst has a few more attempts (48–52), and there is one lone group of 4 at 8.1 s, most likely heartbeats.

Zero glitches, no "both lines low" after start-up: a healthy bus looks like this.

**For the ESP32:** anything that ACKs the general call will receive the full broadcast. A passive sniffer must not ACK, otherwise it changes how the bus behaves. With the panel attached, the panel does the ACKing and the sniffer only listens.

### 10: Cold boot with panel (unit 2)

Panel and board power up together, so there is no NACK phase as in 01: the first heartbeats appear ~2.8 s after power-on, the cyclic broadcast ~6 s, and the panel's request sequence (`E2` → `E3` → `E0`) ~9 s after power-on. Same IDs, same order, same CRC. Zero glitches apart from the power-on edge itself.

Differences to unit 1:

| ID | Unit 1 | Unit 2 | Note |
|---|---|---|---|
| `004C` | 55.0 | 60.0 | Max-temp jumper: 55 °C on unit 1, 60 °C on unit 2. **Confirmed** |
| `0014` | never seen | 21, once at boot | Rated power jumper, unit 2 is set to 21 kW. Only a cold boot shows it, 01 was a hot plug |
| `001A` | 55.0 | 60.0 | Preset 2, factory default on unit 2 |
| `0007` | | 60 | Eco level 60 already set |

*Table 3: Unit 1 vs. unit 2*

### 11: Dial range and preset 2 (unit 2)

```
 5.7390  00 E3 28 00 42 14 C8 27   panel: 20.0, dial at the minimum
 6.0710  00 E3 28 00 21 00 01 56   panel: 0021 = 1
 7.2835  00 E3 20 00 21 00 01 31   board: 0021 = 1 in its cyclic broadcast
 9.4915  00 E3 28 00 21 00 00 1F   panel: 0021 = 0
 9.6123  00 E3 28 00 42 14 E6 B1   panel: 23.0, dial turned up again
[...]
15.6995  00 E3 28 00 42 16 58 B5   panel: 60.0, dial at the maximum
20.7612  00 E3 28 00 1A 02 58 D2   panel: preset 2 = 60.0 (long press 2)
```
*The dial stops at exactly `004D` and `004C`. At 20.0 the display shows "OFF", hence `0021` = off flag. At the maximum there is no equivalent flag.*

`0005` and `0018` stayed at 43.0 the whole time, also while the setpoint was 20.0 or 60.0. They are not the live setpoint.

### 12: Power cycle at 50 °C (unit 2)

Breaker off at 13.7 s, on at 25.2 s. First heartbeats at 28.1 s, `0014` = 21 at 30.9 s, then:

```
31.2956  00 E3 20 00 00 01 F4 41   board: active setpoint 50.0, first broadcast after boot
31.4156  00 E3 10 00 02 00 57 39   CRC-BAD
31.5357  00 E3 20 00 0F 00 00 1E   CRC-BAD
34.2969  28 E3 20 00 00 01 F4 41   board answers the panel's request: 50.0
```
*The panel never sends `0042` during start-up, it reads the setpoint from the board.*

The two broken frames line up with 4 short SCL pulses at 31 s, while the panel is still starting up. Capture 10 (cold boot, same unit) had none, so it's a start-up race rather than a fault. A receiver must simply drop them, which is what the CRC is for.

### 13: Eco cycle at full flow (unit 2)

Setpoint 50 °C, tap fully open (7.6 l/min, 100% power, outlet only reaches ~47 °C because the water comes in at 7 °C).

| Time | Press | Flow `000F` | Power `0010` | Outlet `000E` |
|---|---|---|---|---|
| 8–13 s | eco off | 7.5–7.6 | 100 | rises to 47.0 |
| 13.2 s | → 1 (8.0) | 7.6, no change, the tap is below the limit | 100 | 43–47 |
| 22.1 s | → 2 (7.0) | drifts from 7.6 to 7.0 within ~12 s | 100 | rises to 47.2 |
| 35.4 s | → 3 (6.0) | drops from 7.0 to 6.0 within ~2 s | 88–89 | overshoots to 51.8, settles at 49.6–50.0 |
| 51.3 s | → off | back to 7.6 within ~3 s | 100 | falls to 45 |
| 58.5 s | tap closed | 0 | 0 | |

*Table 4: Eco cycle at full flow*

Eco 3 is the only step where the unit reaches the setpoint, which is exactly what eco is meant to do: less water, but at the temperature you asked for.

During eco 3, the board broadcasts a new ID, `0051`, roughly every 0.5–1 s. It's signed and follows the outlet temperature overshoot: +531, +440, +160, −134, −72, +24, then settles between +96 and +152. It stops ~1.4 s after eco is switched off. A control loop value of some sort, valve or power regulation.

One corrupted frame at 54.3 s together with 2 short SCL pulses, right when the valve opened up again and the power went back to 100%. Harmless on this unit, but it's the same moment the old unit used to die. The valve and power stage do put some noise on the bus.

At 108 s the panel re-read its settings (eco, presets, limits, eco table) without restarting.
