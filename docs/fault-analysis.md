# Fault analysis: panel boot loop

My DEL (about two years old) started crashing while I was capturing the bus. The panel would go into a boot loop, and the main board only recovered after I unplugged the panel. This page documents what the bus showed, because it rules out a few things and might save someone else a lot of guessing.

## Symptoms

1. Switching eco mode with the tap fully open → panel goes into a boot loop
2. Closing the tap after running at 100% power → same
3. Unplugging the panel → main board recovers. Plugging it back in → panel boots normally
4. Later: switched to 21 kW, after which the unit wouldn't boot with the panel attached while eco was set. At 55 °C it crashed on eco 1 and 2 too
5. Finally: the unit won't boot with the panel attached at all. It runs without the panel

It also crashed **without the logic analyzer connected**, so the probe isn't the cause.

## What the bus shows

### The moment of the crash

Capture [05](../captures/05-eco-full-flow-crash.csv), eco 70 → 60 at full flow and 100% power:

```
46.4162  00 E3 28 00 07 00 3C 9F    panel: eco = 60, clean
46.6756  00 70 88 00 03 00 2B F3    CRC-BAD
46.7357  00 3C 62 00 01 08 00 00 F0 CRC-BAD
46.7955  00 E3 20 00 22 00 02 4A    last valid frame
```

Zoomed in on the raw signal, the two broken frames have **~1 µs glitches on both SDA and SCL**. These are extra clock pulses that shift the bits, which is why the bytes look like garbage. The panel's own eco frame right before was perfectly fine.

### The boot loop

```
both lines low 47.262 -> 49.069 s (1807 ms)
both lines low 51.965 -> 53.759 s (1794 ms)
both lines low 56.345 -> 58.200 s (1855 ms)
```
*Output of `decode.py --health` for capture 05*

This is the important bit. I²C lines idle *high* through pull-up resistors. **Both lines held low for almost two seconds means there is no voltage on the pull-ups**: the low-voltage supply has collapsed. Between those gaps, the board's broadcasts get NACKed after the first byte (`00 E3 N`), which is exactly what a booting panel looks like in the start-up capture. Then the supply collapses again, every ~4.7 s.

Capture [07](../captures/07-55c-eco2-crash-on-tap-close.csv) ends the same way: last valid frame at 20.72 s, glitches at 21.0 s, both lines low from 21.27 s until the capture stops.

Glitch counts across all captures:

| Capture | Glitches (<5 µs) |
|---|---|
| 01–04, 06 | 0–14 |
| 05 | 639, all from the moment of the crash onward |
| 07 | 8, right at the crash |

*Table 1: Glitches per capture*

## So what is broken?

It's not the protocol, and it's not the panel firmware choking on a bad frame. Something takes down the low-voltage supply, and the corrupted frames are a symptom, not the cause.

What triggers it:

| Situation | Crash |
|---|---|
| Valve moves (eco change) at full flow and 100% power | yes |
| Tap closes after 100% power (contactors drop out, valve returns) | yes |
| Eco change where flow stays the same (valve likely doesn't move) | no |
| Tap closes at 48–79% power | no |
| Boot with eco set, no water flowing (later on) | yes |

*Table 2: Crash conditions*

It got worse over a single afternoon, from "only at full load" to "won't boot with the panel at all". The last case happens without any heating load, so I suspect the **valve actuator or its driver**, which pulls the supply down when it moves. The unit is two years old, so dried-out capacitors are unlikely. A dying regulator on the main board, or a fault on the panel side drawing too much current, would look the same from the bus.

What I couldn't do: measure the supply voltage while water flows. In my setup that isn't safe, and **I'd strongly recommend you don't try it either unless the mains parts are properly covered.**

## Lessons for an ESP32 replacement

- **Power the ESP32 separately.** If it hangs off the same supply, it goes down with the panel.
- **Check the CRC and throw away bad frames.** Never act on a corrupted frame.
- **Monitor bus health.** Count CRC errors and detect "both lines low". That would have flagged this fault on day one, and it makes a nice "heater fault" sensor in Home Assistant.
- **Isolate the bus.** An I²C isolator such as the ISO1540 protects the ESP32 (and your network) from whatever the board does when it fails.
