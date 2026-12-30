**Language:** [English](midi.md) | [Русский](../ru/midi.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# USB MIDI for HHKB Professional Classic

## Build

The `HHKB_MIDI` flag is available on ANSI and JIS versions of Classic and Classic Type-S. Add `HHKB_JIS` for JIS.

Hybrid and Hybrid Type-S have two constraints.

- **Flash memory.** DMK runs from the STM32L072's 64 KiB flash Bank 2. The standard Hybrid build leaves too little space in that bank for the USB MIDI code and its supporting modules.
- **Bluetooth pin.** Classic drives the piezo with PWM on `PB4` (`TIM3_CH1`). Hybrid and Hybrid Type-S use the same pin as the SPI `MISO` line between the STM32 and the stock Nordic Bluetooth module. Switching `PB4` to PWM would break communication with the module. This constraint applies to the piezo output.

```sh
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC,HHKB_MIDI -c
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC_TYPE_S,HHKB_JIS,HHKB_MIDI -c
```

Prebuilt firmware for Classic ANSI, Classic Type-S ANSI, and Classic Type-S JIS ends in `-MIDI.hfb`. For VIA or DIA, use `hhkb-pro-via-MIDI.json` from the same archive.

## Layout and controls

Press **Fn + Space** to switch between the normal and MIDI base layers. MIDI replaces the third and fourth factory layers. A saved typing layout on layers 2 and 3 falls back to the factory MIDI bindings while MIDI mode is active. VIA settings stay saved. Use the [standard VIA definition](../../via.json) with the MIDI firmware. The [DLE project](../../hhkb_professional_classic_midi.dmk.json) shows the ANSI and JIS MIDI bindings.

Hold **Fn** on the MIDI layer to access additional controls.

- **Notes** send Note On with velocity measured from press speed. Faster presses produce higher velocity. Releasing the key sends Note Off.
- **MOD** and **SUST** send continuous values from key travel on CC1 (modulation) and CC64 (sustain), respectively. The instrument determines whether CC64 supports half-pedaling.
- **PB−** and **PB+** bend down and up in proportion to travel. If both keys are held, their depths subtract. Equal depths or releasing both returns the bend to center.
- **TR−/TR+**, octave and MIDI channel controls, resets, and **ALL OFF** are digital actions. Press depth has no effect on them.

**ANSI MIDI**

![HHKB Classic ANSI MIDI](../../../../docs/assets/midi/hhkb-ansi-midi.png)

**ANSI MIDI Fn**

![HHKB Classic ANSI MIDI Fn](../../../../docs/assets/midi/hhkb-ansi-midi-fn.png)

**JIS MIDI**

![HHKB Classic JIS MIDI](../../../../docs/assets/midi/hhkb-jis-midi.png)

**JIS MIDI Fn**

![HHKB Classic JIS MIDI Fn](../../../../docs/assets/midi/hhkb-jis-midi-fn.png)

## Installing a piezo sounder

The optional piezo sounder plays notes directly from the keyboard. USB MIDI works without it: the keyboard sends MIDI messages, and an external synthesizer or application can play the sound.

Almost any passive piezo sounder that fits inside the case will work. Unplug USB before soldering.

- Connect the **red lead** to STM32 `PB4` (`TIM3_CH1`, the PWM output). The photo shows the solder point to the left of the empty `MD1` Bluetooth footprint. Before soldering, check continuity to `MD1` pad 26 and `PB4`.
- Connect the **black lead** to ground (`GND`). The photo shows the center pad of `MD1`. Check continuity to board ground before soldering.

A **0.5–1.2 kΩ** resistor in series with the red lead is recommended. A passive piezo usually works without it.

![PB4 red lead and GND black lead solder points on the Classic board](../images/classic-piezo-wiring.jpg)

Place the sounder in the open recess beside the board edge, as shown. Route the wires along the edge so the case does not pinch them. After testing the sound, secure the wires near the solder joints with hot glue.

![Piezo sounder in the Classic case recess with wires routed along the board](../images/classic-piezo-placement.jpg)

## How the sound works

- **One monophonic voice.** The most recently played active note sounds on its own. Releasing it brings back the previous active note. When no notes remain, the output goes low. This priority applies to the piezo. USB MIDI still sends all the notes in a chord.
- **Sources and priority.** Local outgoing MIDI events and incoming USB MIDI events share one list of active notes. Notes are tracked by source, MIDI channel, and note number. The firmware keeps up to 32 active notes on ANSI and 16 on JIS, dropping the oldest when full. `Note Off` and zero-velocity `Note On` release a note. `CC120` and `CC123` release all notes for the matching source and channel.
- **Hardware PWM.** The STM32L072 drives `PB4` (`TIM3_CH1`, `AF2`). The MIDI note sets the PWM frequency in equal temperament with A4 at 440 Hz. Velocity changes the duty cycle, reaching 50% at maximum velocity by default. Pitch stays the same. Actual loudness depends on the sounder's resonance and mounting.
- **Pitch Bend.** The range is ±2 semitones. The timer applies new settings at the period boundary, so a held note can bend without restarting. The firmware stores bend state for one MIDI channel per source. While a note from that source is sounding, bend messages on its other channels leave that state unchanged.
- **Other CC messages.** The keyboard sends modulation and sustain over USB MIDI. For local sound, the firmware handles only notes, Pitch Bend, and commands that silence notes.
