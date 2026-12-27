# Strange Pact · Light Field

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the patch](Strange%20Pact%20-%20Light%20Field.vcv)

Use a combined Signal Cult development build with the IMAGE input on Strange Pact. The left monitor shows stationary rings. The right monitor shows the two trajectories. Each oscillator reads the entire picture using its own XY coordinates, even when Dual draws the two paths side by side.

1. Select a stereo device in Audio 2 for the device-neutral copy. Start at low volume. The patch opens stopped. Press RUN once beside the right monitor.
2. Set Couple, Light A and Light B to zero. Stop, tap RST and start again. Listen to the two oscillators without image modulation.
3. Raise Light A. Watch the turquoise orbit change while the red system runs independently. Raise Light B and change Frequency on Seven rings. Compare the sound and both traces.
4. Turn Couple up to let the two systems affect one another. Stop with RUN and tap RST for a repeatable comparison.

The blue cables carry RUN and RST from Gates. PatchMaster controls the first two channels of 8vert. Red carries stereo audio, magenta carries images. Disconnect the right IMAGE cable on Strange Pact to stop output rendering while keeping the panel live. Disconnect the left IMAGE jack too to stop sampling the picture.

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Twin orbits and the adjacent RUN/RST controls |
| Shift+6 | Light into sound, the Strange Pact panel |
| Shift+7 | Seven rings, the source pattern |

## Required modules

Use the development build for Strange Pact, Pattern and Monitor. Rack includes Core Audio 2. Install [VCV Free 8vert](https://library.vcvrack.com/Fundamental/8vert), [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [Stoermelder GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [Stoermelder GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
