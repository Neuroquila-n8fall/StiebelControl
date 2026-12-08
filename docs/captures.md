# Capture log

All captures were taken on 2026-12-08 on a DEL 18/21/24 Plus (jumpered to 18 kW, 55 °C max, except where noted), with an original Saleae Logic at 4 MS/s or more.

**Channel mapping differs:** capture 01 was recorded with SCL on channel 0 and SDA on channel 1. All later captures have SDA on channel 0 and SCL on channel 1.

```bash
python3 tools/decode.py captures/01-connect-sequence.csv --sda 1 --scl 0
python3 tools/decode.py captures/02-setpoint-dial-43-45.csv --sda 0 --scl 1
```

Only capture 01 survived as a `.sal` file. The others are Logic 2 raw CSV exports (every transition with a timestamp), which hold the same digital data.

| # | File | What I did | What it showed |
|---|---|---|---|
| 01 | `01-connect-sequence` | Plugged in the panel | Start-up sequence, see [protocol.md](protocol.md#start-up-sequence) |
| 02 | `02-setpoint-dial-43-45` | Turned the dial from 42.5 to 45 °C | Setpoint command `0042`. Panel is `0x28` |
| 03 | `03-presets-dial-save-eco` | Pressed 1 (38 °C), 2 (55 °C), 1, dial to 45 °C, long press 1, eco ×3 | Presets `0019`/`001A`, saving a preset, eco `0006`/`0007` |
| 04 | `04-hot-water-flow` | 42.5 °C, hot water at low flow, then fully open | Outlet temp, inlet temp, flow, power, state |
| 05 | `05-eco-full-flow-crash` | Tap fully open, eco 80 → 70 → 60 | Power at 100%. **Crash at eco 60**, see [fault-analysis.md](fault-analysis.md) |
| 06 | `06-eco3-low-flow` | Eco 60 already set, low flow (~3 l/min) | No crash, clean bus. The eco change itself happened before the capture |
| 07 | `07-55c-eco2-crash-on-tap-close` | 55 °C, full flow, switch to eco 70, close tap | Eco change fine. **Crash right after the tap closed** |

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
