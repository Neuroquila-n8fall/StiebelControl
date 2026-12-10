# StiebelControl

Reverse engineering the bus between the control panel and the main board of a Stiebel Eltron DEL instantaneous water heater, with the goal of controlling it from Home Assistant.

## Purpose and Aim

The DEL has a nice front panel with a dial, two preset buttons and an eco button, and that's it. There is no official way to read the outlet temperature, flow or power draw, let alone set the temperature from anywhere other than the bathroom.

The panel talks to the main board over a two-wire bus. This repository documents what travels over that bus, and the long-term goal is an ESP32 sitting on that bus and exposing everything to Home Assistant:

- Read setpoint, inlet/outlet temperature, flow, heating power and operating state
- Estimate electrical power and energy for the Home Assistant energy dashboard, no extra meter needed (within ~7%, see [protocol.md](docs/protocol.md#power))
- Set the temperature and eco mode
- Optionally replace the panel entirely

If you have done something similar with [JunkersControl](https://github.com/Neuroquila-n8fall/JunkersControl), this is the same idea for hot water.

## A word of warning

**This is a mains-powered appliance drawing up to 24 kW on three phases. The panel connector sits on the same board that switches 400 V. Do not open the unit unless you are qualified to do so, and never probe anything while it is powered and the cover is off unless you know exactly where the dangerous parts are.**

**Messing with the panel bus can make the heater misbehave. A water heater that heats when it shouldn't, or doesn't stop when it should, can scald you.** The research here is read-only. The [sample firmware](docs/firmware.md) can write to the bus, but it has never been run against a real heater. It is not production tested.

No, really: if you're not sure, ask a qualified electrician. This repository won't help you if something goes wrong.

## Status

| Area | State |
|---|---|
| Physical layer | ✅ I²C, multi-master, ~16 kHz |
| Framing and checksum | ✅ Confirmed on every captured frame |
| Setpoint, presets, eco | ✅ Confirmed by pressing buttons and watching the bus |
| Live values (temperatures, flow, power) | 🟡 Likely, plausible against physics, not verified with a meter |
| Writing to the bus | 🟡 Sample code, untested on hardware |
| ESP32 / Home Assistant integration | 🟡 [Sample firmware](docs/firmware.md): MQTT + HA discovery, **not production tested** |

## What's in here

| Path | Content |
|---|---|
| [docs/protocol.md](docs/protocol.md) | Bus wiring, frame layout, CRC, commands and the parameter ID map |
| [docs/hardware.md](docs/hardware.md) | Panel connector (RAST 2.5), levels, parts and wiring for an ESP32 tap |
| [docs/captures.md](docs/captures.md) | Log of every capture: what was done and what it showed |
| [docs/fault-analysis.md](docs/fault-analysis.md) | How my unit died and what the bus showed while it did |
| [docs/firmware.md](docs/firmware.md) | Sample ESP32 firmware: MQTT, Home Assistant discovery, writing. **Not production tested** |
| `src/`, `include/`, `platformio.ini` | The sample firmware (PlatformIO, same layout as JunkersControl) |
| [tools/decode.py](tools/decode.py) | Decoder for Saleae Logic 2 CSV exports |
| [captures/](captures/) | Raw captures (CSV, one `.sal`) |

## Prerequisites

To follow along or reproduce the captures, you need:

1. A Stiebel Eltron DEL 18/21/24 Plus (other DEL variants may well use the same protocol, untested)
2. A logic analyzer. I used an original Saleae Logic (8 channel) with Logic 2
3. Python 3 for the decoder, no extra packages needed

## Quick start

Export a capture from Logic 2 with "Export Raw Data" → CSV, then:

```bash
python3 tools/decode.py digital.csv --sda 0 --scl 1           # every frame
python3 tools/decode.py digital.csv --sda 0 --scl 1 --changes # only value changes
python3 tools/decode.py digital.csv --sda 0 --scl 1 --health  # glitches and bus dropouts
```

```
   14.5888  00 E3 28 00 42 16 26 F1    AAAAAAAA  PANEL cmd E3 id 0042 = 5670 (55.0 °C)  [setpoint command, 0x1400 | °C×10]
   14.6020  00 E3 20 00 00 02 26 D2    AAAAAAAA  BOARD cmd E3 id 0000 = 550  [active setpoint, °C×10]
```
*The panel requests 55 °C, the board confirms it about 13 ms later.*

Logic 2's built-in I²C analyzer works too. Set SDA/SCL to your channels and you get the raw bytes, but no checksum check or ID names.

## Roadmap

1. ~~Replacement unit (identical model): confirm the ID map~~ ✅
2. ~~Measure bus voltage levels~~ ✅ 5 V, see [hardware.md](docs/hardware.md)
3. Build the ESP32 tap and test the [sample firmware](docs/firmware.md) read-only on the real bus
4. Test writing setpoint, on/off and eco from the ESP32
5. Panel emulation (maybe)

Open questions are tracked as [issues](https://github.com/Neuroquila-n8fall/StiebelControl/issues).

## Contributing

Got a DEL (or a DHB, DCE...) and a logic analyzer? Captures from other models are very welcome, especially ones that show IDs I haven't seen yet. Open an issue with the capture and a note of what you did while recording.

## License

[CC0 1.0 Universal](LICENSE): public domain, do whatever you like with it. Same as JunkersControl.
