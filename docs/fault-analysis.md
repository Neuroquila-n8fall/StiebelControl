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
| Boot with the panel attached (at the very end) | yes |
| Running without the panel | no, never |

*Table 2: Crash conditions*

## Conclusion: the low-voltage supply ran out of headroom

After replacing the unit with an identical one, a few more things became clear:

1. **The pull-ups sit on the main board** (see [capture 08](captures.md#08-and-09-no-panel)). Both lines held low for ~1.8 s therefore means the *main board's* low-voltage rail was gone, not just the panel. Off for ~1.8 s, back for ~3 s, off again: that is what a supply looks like that trips on overload and keeps retrying, or a supervisor stuck in a reset loop.
2. **The triggers are normal operation.** The healthy unit goes through exactly the same moments in [capture 13](captures.md#13-eco-cycle-at-full-flow-unit-2): valve throttling at full flow, valve opening with power jumping back to 100%, tap closing. It shows a couple of short glitches and one bad frame at the same spot and carries on. These events *do* load the supply for a moment. A healthy unit has the headroom, the old one didn't.
3. **The panel was the last straw.** Without the panel, the old main board ran fine to the end. With it, it eventually couldn't even boot.

> **Warning sign:** if your DEL starts crashing or the panel boot-loops when the eco valve moves or the tap closes at full power, the low-voltage supply is not sufficient any more. It will get worse, mine went from "only at full load" to "won't boot with the panel" in one afternoon. Treat it as a hardware fault, not a glitch.

Which part exactly gave up can't be told from the bus. The candidates:

| Suspect | Fits | Fits less |
|---|---|---|
| Weak low-voltage supply on the main board (regulator, its capacitor, a solder joint) | Got worse within hours, failed under load, ran without the panel | Nothing. My favourite |
| Valve actuator drawing too much, e.g. scaled up and stalling | Crashes started exactly when the valve moved | Failing to boot without water flowing only fits if the valve homes at power-up (unknown) |
| Old panel drawing too much current | Ran without the panel | The crashes followed valve and load, not anything on the panel |

*Table 3: Suspects*

Plugging the old panel into the new unit would separate the panel from the main board: if the new unit runs fine with it, the fault is on the old main board. Telling supply and valve apart would mean measuring on a powered board with the mains parts exposed. **Don't**, unless they are properly covered.

What I couldn't do: measure the supply voltage while water flows. In my setup that isn't safe, and **I'd strongly recommend you don't try it either unless the mains parts are properly covered.**

## Lessons for an ESP32 replacement

- **Power the ESP32 separately.** Not from the panel connector, even if it carries a supply pin. That supply is exactly what failed here: it goes down with the panel, and an extra load makes it fail sooner.
- **Check the CRC and throw away bad frames.** Never act on a corrupted frame.
- **Monitor bus health.** Count CRC errors and detect "both lines low". That would have flagged this fault on day one, and it makes a nice "heater fault" sensor in Home Assistant.
- **Isolate the bus.** An I²C isolator such as the ISO1540 protects the ESP32 (and your network) from whatever the board does when it fails.
