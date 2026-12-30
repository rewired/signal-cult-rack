# 6V6GT and KT88 beam tetrode calibration

Run `python audio/tests/fit_beams.py` with NumPy and SciPy. It fits the hand-read
samples, prints the coefficients, checks the objective against the rounded
coefficients in `beams.hpp`, then evaluates the deployed parameter sets.

## Inputs and fit

- [GE ET-1914, March 1955](https://r-type.org/pdfs/6v6gt.pdf), pp. 2, 3 and 5.
  Plate and screen current versus plate voltage at 250 V screen, plus
  transfer curves for screen voltages from 100 to 250 V. Screen current
  uses the right-hand scale on p. 3.
- [Genalex KT88, issue 5, December 1974](https://frank.pocnet.net/sheets/086/k/KT88.pdf),
  pp. 2, 3, 6 and 7. Plate curves for 100, 150, 200 and 300 V screen.
  The dashed screen curves cover only zero grid bias.

These are typical manufacturer curves. Reading values from the scans adds
uncertainty, especially at the knee. No new hardware measurements were made.
The empirical model combines a softened drive, plate feedback and a smooth
beam knee. The screen branch shares the drive, with separate broad and narrow
capture terms to approximate current redistribution near low plate voltage.
No explicit secondary emission dip or positive control grid model is fitted.
The curves extrapolate outside the sampled voltages. Numerical guards at
2000 V plate, 800 V screen and −500 V grid are not device ratings.

Bounded nonlinear least squares weights the nominal DC point, transconductance,
plate resistance and push-pull idle point alongside the curve readings. A first
drive law proportional to effective voltage to the 3/2 power underpredicted
KT88 push-pull idle screen current (0.14 mA against 1.7 mA). The revised law
uses a rationally scaled square and adds the idle point to the fit. Weighted
residual norms went from 56.9 to 11.5 for 6V6GT and 256.3 to 17.8 for KT88
during the final fit. These norms are optimizer diagnostics.

| Curve fit | Plate RMS error | Screen RMS error | Worst screen error |
|---|---:|---:|---:|
| 6V6GT | 2.81 mA | 1.89 mA | 4.75 mA |
| KT88 | 10.36 mA | 7.73 mA | 21.90 mA |

At 250 V plate and screen the 6V6GT gives 45.27 / 4.24 mA (plate / screen)
at −12.5 V against 45 / 4.5 mA. KT88 gives 141.00 / 3.00 mA at −15 V
against 140 / 3 mA. The 6V6GT push-pull idle screen current is high
(2.49 versus 2 mA per tube), which affects predicted sag.

Two additional 6V6GT operating points were held out. At 180 V plate and
screen and −8.5 V grid we obtain 31.64 / 3.22 mA against 29 / 3 mA. At
315 V plate, 225 V screen and −13 V grid the model gives 34.93 / 2.10 mA
against 34 / 2.2 mA.

## Independent sinusoidal load checks

The comparison uses ideal transformer loading, fixed cathode-relative
supplies and 1024 samples of one sine period. Single-ended (SE) load is
applied to the AC current only. Push-pull (PP) half-winding voltage is
the current difference times a quarter of the plate-to-plate impedance.
The full-output results were excluded from fitting. Each cell gives
simulation / datasheet, with mean currents **per tube** in mA.

| Stage and peak drive per grid | Plate | Screen | W | THD % |
|---|---:|---:|---:|---:|
| 6V6GT SE, 250/250 V, 5 kΩ, 12.5 V | 49.64 / 47 | 7.35 / 7 | 4.71 / 4.5 | 8.90 / 8 |
| 6V6GT PP, 285/285 V, 8 kΩ, 19 V | 47.55 / 46 | 7.28 / 6.75 | 14.18 / 14 | 1.55 / 3.5 |
| KT88 PP, 552/300 V, 4.5 kΩ, 33.5 V | 137.50 / 145 | 13.57 / 15 | 94.99 / 100 | 3.55 / 2.5 |

The largest relative distortion mismatch is 6V6GT push-pull. A close
power match does not establish a correct harmonic spectrum. The KT88
single-ended 1.6 kΩ load is a design choice. Screen peak shape, mismatch
between individual tubes, transformer losses and transient compression
require independent verification. The figures above describe the static
load checks, not the full Rack circuit.
