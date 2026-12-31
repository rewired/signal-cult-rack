# Hot Cathode power stages

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) ·
[EL84 and EL34](pentodes.md) · [6V6GT and KT88](beams.md) · [300B](direct.md)

The device reports document the training data, held-out samples and ideal
load tests. All numbers below come from the C++ power circuit, before the
Rack trims and resampling filters. No new physical tubes were measured.

## Bench

Run from the plugin root with a C++17 compiler.

```sh
g++ -O3 -std=c++17 audio/tests/power.cpp -o power-test
./power-test
```

The test lets each stage settle for one second at 96 kHz, applies 200 ms
of 1 kHz sine, then checks recovery after 800 ms of silence. Peak source
voltage is 1.048 times the per-grid nominal peak to approximately offset
the driver loss. Power is the fundamental across the reflected load.
THD includes H2–H10 over the last ten cycles. The early window covers cycles
2–11. The dynamic level change uses RMS including harmonics. The screen
drop is sampled at burst end relative to pre-burst idle at the supply node,
before subtracting the change in cathode voltage.

| Tube | Mode | Plate / screen V | Bias V | Load kΩ | Peak V | Fixed W / THD % | Dynamic W / THD % | Screen drop V | Bias shift V | Late / early dB |
|---|---|---|---:|---:|---:|---|---|---:|---:|---:|
| EL84 | SE | 250 / 250 | −7.3 | 5.2 | 6.08 | 5.90 / 10.07 | 5.38 / 11.17 | 4.42 | 0.31 | −0.17 |
| EL84 | PP | 300 / 300 | −9.36 | 8 | 14.14 | 26.36 / 13.65 | 19.22 / 4.56 | 18.16 | 2.95 | −0.69 |
| 6V6GT | SE | 250 / 250 | −12.5 | 5 | 12.5 | 4.68 / 8.90 | 4.29 / 10.56 | 10.65 | 0.33 | −0.20 |
| 6V6GT | PP | 285 / 285 | −19 | 8 | 19 | 14.20 / 1.56 | 9.27 / 0.27 | 27.05 | 1.59 | −1.39 |
| EL34 | SE | 250 / 250 | −13.5 | 2 | 12.3 | 9.17 / 9.71 | 8.48 / 11.17 | 4.16 | 0.42 | −0.17 |
| EL34 | PP | 332.5 / 341.7 | −22.49 | 3.4 | 29.7 | 49.67 / 7.51 | 32.36 / 6.08 | 23.48 | 7.36 | −0.96 |
| KT88 | SE | 250 / 250 | −15 | 1.6 | 15 | 14.16 / 9.52 | 12.74 / 11.16 | 7.10 | 0.87 | −0.17 |
| KT88 | PP | 552 / 300 | −34 | 4.5 | 33.5 | 95.12 / 3.54 | 33.16 / 10.93 | 4.22 | 9.08 | −2.77 |
| 300B | SE | 350 / — | −74 | 3 | 74 | 8.57 / 5.09 | 7.49 / 9.63 | — | 3.55 | −0.15 |
| 300B | PP | 350 / — | −74 | 6 | 74 | 17.60 / 0.01 | 16.33 / 0.15 | — | 2.75 | −0.19 |

Fixed uses fixed bias and stiff supplies. Dynamic uses cathode feedback and
nominal source resistance. Both include driver and core. Switching the
KT88 to cathode feedback at the fixed-bias reference settings is deliberately
a different circuit. Compare its 100 W manufacturer point with the **fixed**
column. The 300B PP configuration uses a matched pair and ideal phase splitter,
so even harmonics cancel very strongly. The 300B PP and KT88 SE loads are
design examples. None of the burst responses is a measured attack or release
time for a specific commercial amplifier.

## Iterations and verification

1. Fit static current surfaces and compare ideal loads independently of the
   supply. Do not equate closely matched watts with closely matched THD.
2. Check the two RC nodes against [Kuehnel's 5E3 example](https://www.ampbooks.com/mobile/dsp/power-supply/).
   A 46 mA plate and 8 mA screen increment over 200 ms at 48 kHz gives
   31.06 and 63.80 V drop respectively with 593 Ω, 5 kΩ and two 16 µF
   capacitors. This is a numerical circuit check with imposed currents.
3. Deriving bias resistance from the first audio frame caused unintended
   dependence on initial CV. Reference the calibrated nominal point instead.
   For the EL84 and EL34 PP cathode fixtures use the published shared 130 Ω
   and idle currents. EL84 moved from 23.96 W / 10.01% to 19.22 W / 4.56%
   against 17 W / 4%. EL34 moved from 34.49 W / 4.85% to 32.36 W / 6.08%
   against 35 W / 5%. The second result is less close. These RC supplies
   differ from the original fixtures, including the EL34 unbypassed screen
   resistor. Treat both comparisons as sensitivity checks.
4. Sweep the wiring, drive, supply and load at 88.2 and 384 kHz. At high DC
   current the linear core needed more flux range than the saturating core.
   Check that a constant bias on the primary leaves under 10 mV at the
   secondary referred to the primary after settling. Rack tests cover stereo
   normalisation, switching, CV removal, finite output and delay.

## Scope of the models

The implementation evaluates compact fitted functions directly. A bounded
secant solve balances the primary against the instantaneous currents. PP
uses Raa/4 and opposite grid drives. The screen tap contributes its share
of winding current. Plate excursion is limited to ± the available rail.
A 16 Hz nominal magnetising branch integrates winding voltage with an
optional cubic saturation term. This is a simplified transformer without
hysteresis, winding parasitics or a speaker impedance model.

The 10 kΩ driver, 22 nF coupling, 220 kΩ grid return, positive-grid diode,
220 µF cathode bypass, supply resistances and core curvature are engineering
approximations. Device curves stop at zero grid voltage while positive G1
draws charge. Supply and bias are updated after each oversample. Shared
stereo averages the two channels' rail states once per Rack frame. Separate
screen supply, 21% (6V6GT) or 40% tap, and triode strapping are selectable
except on the screenless 300B. The taps are design choices. No model of
secondary-emission negative resistance, rectifier ripple or thermal drift
is claimed. Manufacturer plots, especially low-voltage G2 for the EL34,
do not constrain all of these effects.
