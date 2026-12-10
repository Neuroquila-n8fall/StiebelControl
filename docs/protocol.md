# Panel bus protocol

Everything here was derived from captures on a single DEL 18/21/24 Plus. See [captures.md](captures.md) for the evidence behind each claim.

Confidence markers used below:

- **confirmed**: tested by a deliberate action, e.g. turning the dial and watching the value change
- **likely**: consistent with physics and behaviour, not verified with a meter
- **unknown**: seen on the bus, meaning not yet clear

## Physical layer

| Property | Value |
|---|---|
| Bus | I²C (SDA + SCL + GND) |
| Clock | ~16 kHz (period 62–65 µs), well below standard mode |
| Topology | Multi-master: both panel and board initiate transfers |
| Addressing | 7-bit, write-only. Nobody ever reads |
| Pull-ups | On the main board, supplied from its low-voltage rail. If both lines sit low for seconds, that rail is gone, see [fault-analysis.md](fault-analysis.md) |
| Retries | A NACKed message is retried 3 times, 10–40 ms apart |

*Table 1: Physical layer*

Measured on unit 2 at the panel connector, unit idle:

| Measurement | Value |
|---|---|
| SDA / SCL idle level | 5 V |
| Panel supply pin | 5 V |
| Panel GND to protective earth | 0.16 V |

*Table 1a: Bus levels*

**The bus is 5 V. An ESP32 is not 5 V tolerant and needs a level shifter or isolator.** 0.16 V from GND to earth means the low-voltage side is not sitting on a phase, but it doesn't prove the supply is isolated. Isolate anyway.

Why is a slow 16 kHz clock interesting? Because it makes bit-banging on an ESP32 trivial and keeps you independent of the ESP32's I²C peripheral, which has a hard time with multi-master and general call.

## Nodes

| Address (8-bit, as on the wire) | 7-bit | Node |
|---|---|---|
| `0x00` | `0x00` | General call (broadcast) |
| `0x20` | `0x10` | Main board |
| `0x28` | `0x14` | Panel |

*Table 2: Nodes*

Panel = `0x28` is **confirmed**: only `0x28` sends anything when the dial is turned or a button is pressed.

## Frame layout

```
[dest] [cmd] [sender] [ID hi] [ID lo] [value hi] [value lo] [CRC]
```

Shorter frames exist (heartbeats `[dest] [cmd] [sender] [CRC]`, request/ack `[dest] [cmd] [sender] [ID hi] [ID lo] [CRC]`). The sender's address is always the third byte, so you never have to guess who is talking.

### Checksum

CRC-8, polynomial `0x49`, init `0x00`, no reflection, no final XOR, calculated over everything **after** the destination byte (`cmd` up to the last value byte). Valid on every intact frame in every capture so far.

```python
def crc8(data, poly=0x49):
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = ((crc << 1) ^ poly) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc

crc8([0xE3, 0x28, 0x00, 0x42, 0x16, 0x26])  # -> 0xF1, setpoint 55.0 °C
```

## Commands

| Cmd | Meaning | Example | Confidence |
|---|---|---|---|
| `E3` | Value broadcast / response | `00 E3 20 00 0E 01 A1 A2`: board, outlet temp = 41.7 | confirmed |
| `E2` | Request a value | `20 E2 28 00 05 90`: panel asks board for ID `0005` | likely |
| `E0` | Acknowledge a response | `20 E0 28 00 05 26` | likely |
| `F2` / `F3` / `F0` | Same request/response/ack pattern for the `0x03xx` ID range | `28 F3 20 03 9F 00 50 C7` | likely |
| `C0` / `C1` / `C2` | Heartbeats on general call, every ~1.9 s | `00 C1 28 FD` | likely |

*Table 3: Commands*

## Parameter IDs

All values are 16-bit big-endian. Temperatures are °C × 10 (425 = 42.5 °C).

| ID | Sender | Meaning | Format | Confidence |
|---|---|---|---|---|
| `0000` | board | Active setpoint | °C×10 | confirmed |
| `0042` | panel | **Setpoint command** | `0x1400 \| °C×10` | confirmed |
| `0019` | panel / board | Preset "1" | °C×10 | confirmed |
| `001A` | board | Preset "2" | °C×10 | confirmed |
| `0007` | panel | Eco flow limit, kept while eco is off | l/min×10 (80 / 70 / 60) | confirmed |
| `0006` | panel | Eco on/off | 0 off, 1 on | confirmed |
| `039F`–`03A1` | board | Eco step table (80, 70, 60) | | likely |
| `000E` | board | Outlet temperature | °C×10 | likely |
| `000D` | board | Inlet temperature | °C×10 | likely |
| `000F` | board | Flow | l/min×10 | likely |
| `0010` | board | Heating power | % of rated power | likely |
| `0022` | board | Operating state | 1 idle, 2 heating, 4/5 start-up | likely |
| `004C` | board | Maximum setpoint, set by jumper (55.0 on unit 1, 60.0 on unit 2, both matching the jumper) | °C×10 | confirmed |
| `0014` | board | Rated power set by jumper, sent once at cold boot (21 on unit 2, jumpered to 21 kW) | kW | likely |
| `004D` | board | Minimum setpoint, the dial stops at 20.0 | °C×10 | confirmed |
| `0005`, `0018` | board | Unknown, both 43.0 on both units. Not the live setpoint and not the stored one: they stay at 43.0 with the setpoint anywhere from 20 to 60 and across a power cycle. A factory default? | °C×10? | unknown |
| `0017`, `0028`, `03A2`, `03A3` | board | Read by the panel at start-up, always 0 | | unknown |
| `0021` | panel / board | **Off.** The panel shows "OFF" at the dial minimum (20.0) and sets this to 1 ~0.3 s later, then clears it to 0 right before the dial is turned up again. The board mirrors it in its cyclic broadcast | 0 on, 1 off | confirmed |
| `0004`, `0015`, `0016` | board | Unknown, always 0 | | unknown |
| `004F` | board | Unknown, seen once each as 4 and 5 | | unknown |
| `0051` | board | Only seen while eco 3 throttled the flow at full demand. Signed, swings +531 → −134 → settles at +100…150, stops ~1.4 s after eco off. Looks like a control loop value (valve or power) | signed | unknown |
| `0041` / `0052` | board / panel | Heartbeat payload, always `0x0200` | | unknown |

*Table 4: Parameter IDs*

### Setpoint command (`0042`)

```
00 E3 28 00 42 15 C2 D3
│  │  │  └──┘  └──┘ └─ CRC
│  │  │   ID   0x15C2 = 0x1400 | 0x1C2 → 450 → 45.0 °C
│  │  └ sender: panel
│  └ cmd
└ general call
```

The low 10 bits carry the temperature, `0x14` in the high byte has never changed so far, across the full range of 20.0 to 60.0 °C. Preset buttons send the preset's value the same way. The board answers with `0000` about 7–14 ms later and repeats it once more shortly after.

The dial does **not** send one frame per detent. While it is being turned, the panel sends the current value on a fixed ~553 ms grid, so fast turns skip values (20.0 → 23.0 → 26.0 → 32.0) and a dial resting at an end stop sends the same value a few times.

### Presets

Long-pressing "1" sends `00 E3 28 00 19 <°C×10> CRC`, which stores the current setpoint as preset 1. Long-pressing "2" does the same with `001A` (confirmed in capture 11). The board doesn't answer, and neither ID is part of its cyclic broadcast.

### Eco

One button cycles through four steps: off → 1 → 2 → 3 → off. Each press sends `0006` twice, then `0007`:

| Display | `0006` | `0007` | Flow limit |
|---|---|---|---|
| off | 0 | unchanged (last level) | none |
| 1 | 1 | 80 | 8.0 l/min |
| 2 | 1 | 70 | 7.0 l/min |
| 3 | 1 | 60 | 6.0 l/min |

*Table 5: Eco steps*

The values match the board's table at `039F`/`03A0`/`03A1`. They are flow limits in l/min×10, enforced by the motorised valve: confirmed in [capture 13](captures.md#13-eco-cycle-at-full-flow-unit-2), where the flow settled at exactly 7.0 and 6.0 l/min.

So to set eco from an ESP32, send `0006` and `0007`. To switch it off, send `0006` = 0 only.

### Power

At 7.2 l/min, heating water by about 34 K takes about 17 kW. The unit was jumpered to 18 kW and `0010` read 100. That's why I read `0010` as percent of the jumpered rated power.

Unit 2 backs this up. Comparing the electrical power (`0010` × `0014`) with the heat actually put into the water (flow × 4.186 kJ/(kg·K) × (outlet − inlet)) in capture 13:

| Phase | Flow | ΔT | `0010` | Electrical | Thermal | Thermal / electrical |
|---|---|---|---|---|---|---|
| Eco 1, 100% | 7.57 l/min | 36.9 K | 100 | 21.0 kW | 19.5 kW | 0.93 |
| Eco 2, 100% | 7.39 l/min | 37.6 K | 100 | 21.0 kW | 19.4 kW | 0.92 |
| Eco 3, regulating | 5.99 l/min | 41.8 K | 89 | 18.7 kW | 17.5 kW | 0.93 |
| Eco off, 100% | 7.60 l/min | 37.2 K | 100 | 21.0 kW | 19.7 kW | 0.94 |

*Table 6: Electrical vs. thermal power, unit 2 at 21 kW*

The ratio stays at 0.92–0.94 whether the unit runs flat out or regulates, so both readings scale the same way. The ~7% gap is most likely the supply voltage: the rated power applies at 400 V, and a heating element's power goes with the voltage squared, so 386 V would already explain it. Sensor placement and flow meter tolerance could add to it. Not measured.

For energy monitoring, `0010` / 100 × `0014` kW is a usable estimate of the electrical power, probably a few percent on the high side.

## Setpoint storage

The **main board** stores the setpoint, not the panel. After a power cycle at 50 °C, the board's first broadcast is `0000` = 50.0, before the panel has sent anything, and the panel simply reads it back. An ESP32 doesn't have to re-send the setpoint after a power cut. See [capture 12](captures.md#12-power-cycle-at-50-c-unit-2).

## Without the panel

The main board runs fine without the panel. On the bus it keeps sending its cyclic broadcast into the void: general call address only, NACKed, 4 attempts per message, every ~3.1 s, forever. See [captures 08 and 09](captures.md#08-and-09-no-panel).

## Start-up sequence

From [01-connect-sequence](../captures/01-connect-sequence.csv) (panel plugged in):

1. Board broadcasts `00 E3` every 10–100 ms. The panel ACKs the general-call address but NACKs the data byte: it isn't ready yet. Lasted ~2.8 s.
2. Heartbeats start: `00 C1 28`, `00 C0 20 0041`, `00 C2 20`, `00 C0 28 0052`.
3. Board starts its cyclic broadcast of `0000, 0004, 0005, 000D, 000F, 0010, 0015, 0016, 0018, 0021, 0022` at 60 ms intervals, repeating every ~3 s.
4. Panel requests about 17 IDs one by one (`E2` → `E3` → `E0`), including presets, eco level and the eco table.

While water flows, the cycle gets denser and `000E`/`000F` are sent more often.

The panel also re-reads part of its settings (`0006`, `0007`, presets, limits, eco table) on its own from time to time, without a restart. Seen ~57 s after the last button press in capture 13.
