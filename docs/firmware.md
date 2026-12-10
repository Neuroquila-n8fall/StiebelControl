# Sample firmware: ESP32 → MQTT → Home Assistant

> **This is sample code. It is not production tested.**
>
> It compiles, and it does what the captures in this repository say the panel does. That's all. It has **not** been run against a real heater yet. Writing to the panel bus can make the heater misbehave, and a water heater that misbehaves can scald you. If you flash it, you do so at your own risk, and I strongly recommend starting with the read-only build.

## What it does

- Listens to the panel bus passively and decodes every frame, checksum included
- Publishes the values to MQTT, one retained topic per value
- Announces everything to Home Assistant via MQTT discovery
- Optionally (`readwrite` build) writes setpoint, on/off and eco, using exactly the frames the panel sends

## Builds

| Environment | Bus pins | Home Assistant |
|---|---|---|
| `readonly` (default) | Inputs only. This build **physically cannot** drive the bus | Sensors only |
| `readwrite` | Open-drain in/out | Sensors + target temperature, eco and on/off |
| `xiao_readonly` / `xiao_readwrite` | Same, for the Seeed XIAO ESP32-S3 (D4 = SDA, D5 = SCL) | Same |

*Table 1: PlatformIO environments*

```bash
cp include/arduino_secrets.example.h include/arduino_secrets.h   # WiFi + MQTT credentials
pio run -e readonly -t upload
pio device monitor
```

The bus pins default to GPIO 21 (SDA) and GPIO 22 (SCL) on `esp32dev`, GPIO 5 / 6 on the XIAO, and can be changed with `BUS_SDA_PIN` / `BUS_SCL_PIN` in `platformio.ini`. Everything else lives in `include/configuration.h`.

## Wiring

See [hardware.md](hardware.md). In short: ESP32 → ISO1540 (or TXS0102 for the prototype) → panel cable, ESP32 powered from its own supply, **never** from the panel's 5 V. With the TXS0102 the ESP32-side pull-ups are built in.

## Source layout

Same structure as [JunkersControl](https://github.com/Neuroquila-n8fall/JunkersControl):

| File | Content |
|---|---|
| `src/main.cpp` | Setup and main loop |
| `src/bus_processor.cpp` | Interrupt-driven receiver, bit-banged multi-master sender, CRC |
| `src/heater.cpp` | Frame decoding, heater state, commands |
| `src/mqtt.cpp` | MQTT client, publishing, command topics |
| `src/ha_autodiscovery.cpp` | Home Assistant discovery |
| `src/configuration.cpp` | Configuration (compile time in this sample) |
| `src/wifi_config.cpp` | WiFi |

*Table 2: Source files*

## MQTT topics

Everything lives below `stiebel/del/` (`configuration.Mqtt.BaseTopic`), retained:

| Topic | Example | Source ID |
|---|---|---|
| `setpoint` | `42.5` | `0000` |
| `outlet` / `inlet` | `43.5` / `7.2` | `000E` / `000D` |
| `flow` | `6.0` (l/min) | `000F` |
| `power` | `88` (%) | `0010` |
| `state` | `idle`, `heating`, `starting` | `0022` |
| `heating` | `ON` / `OFF` | `0022` = 2 |
| `enabled` | `ON` / `OFF` | `0021` |
| `eco` | `off`, `1`, `2`, `3` | `0006` + `0007` |
| `eco_limit` | `6.0` (l/min) | `0007` |
| `min_setpoint` / `max_setpoint` | `20.0` / `60.0` | `004D` / `004C` |
| `rated_power` | `21` (kW) | `0014` |
| `electrical_power` | `18690` (W, estimated) | `0010` × `0014` |
| `energy` | `1.234` (kWh, estimated, since boot) | integrated `electrical_power` |
| `control_0051` | `120` | `0051` |
| `bus_problem` | `ON` / `OFF` | no valid frame for 10 s, or both lines low |
| `valid_frames` / `crc_errors` | counters | |
| `status` | `online` / `offline` | availability (last will) |

*Table 3: Published topics*

Commands (readwrite build only): `setpoint/set` (°C, rounded to 0.5), `enabled/set` (`ON`/`OFF`), `eco/set` (`off`, `1`, `2`, `3`).

### Power and energy

`electrical_power` is the power level (`0010`, %) times the rated power (`0014`, kW). Against the heat actually put into the water it reads ~7% high, see [protocol.md](protocol.md#power). Good enough for the Home Assistant energy dashboard: `energy` is announced as `total_increasing` in kWh and can be added there directly.

Two catches:

- **The rated power is only sent at a cold boot of the heater.** If the ESP32 starts later, set `HEATER_RATED_KW` in `platformio.ini` to your power jumper as a fallback, otherwise there is no estimate until the next power cut.
- **`energy` starts at 0 after every restart of the ESP32.** Home Assistant treats that as a new meter cycle for `total_increasing`, so the statistics stay correct. Counting pauses while the bus isn't healthy.

Some values only appear after the panel has read them from the board: eco, limits and rated power are sent at panel start-up and when the panel re-reads its settings. Until then the topics stay empty and HA shows them as unknown.

## How writing works

The firmware replays what the panel sends, with the panel's own sender address (`0x28`):

| Action | Frames |
|---|---|
| Set temperature | (`0021` = 0 if off), then `0042` = `0x1400` \| °C×10 |
| Off | `0042` = minimum, ~0.3 s later `0021` = 1 |
| On | `0021` = 0, then `0042` = last setpoint |
| Eco 1–3 | `0006` = 1 twice, then `0007` = 80 / 70 / 60 |
| Eco off | `0006` = 0 twice, then `0007` = last level |

*Table 4: Commands*

Before each frame it waits for the bus to be idle for 3 ms, then sends as a normal I²C master with clock synchronisation and arbitration. If the main board or the panel starts at the same time, one of them wins arbitration (they always do, their sender byte is lower or equal) and we retry, up to 4 attempts, 10–40 ms apart, which is what the main board does itself. Setpoints are clamped to the jumpered limits; until those are known, 20–55 °C is used. Commands are ignored while the bus isn't healthy.

## Known gaps

These are the reasons this is a sample and not a release:

1. **Never run on a real heater.** Timing, arbitration and the receiver are untested on hardware.
2. **Does the panel display follow?** We send as `0x28`, the panel's own address. Whether the panel's display updates to a setpoint it didn't send is unknown.
3. **Receiving runs at ~64,000 interrupts per second.** Fine on a dual-core ESP32 with WiFi on the other core, probably shaky on a single-core ESP32-C3. The checksum catches corrupted frames, but if you see a lot of CRC errors, that's why. Moving the receiver to RMT or I2S sampling would be the proper fix.
4. **No OTA, no web config.** JunkersControl has both, this sample doesn't.
5. **Eco state is unknown after a restart** until the panel re-reads it. The firmware doesn't request values itself, because the board's answer would go to the panel's address.

Found something? Open an issue, see the [issue list](https://github.com/Neuroquila-n8fall/StiebelControl/issues).
