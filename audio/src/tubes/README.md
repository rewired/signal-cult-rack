# Hot Cathode circuit models

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

See [power stages and dynamic tests](power.md) for EL84, 6V6GT, EL34, KT88 and 300B.

The triode stage provides a numerical reference for Audio development. Hot Cathode uses the buffered circuit described below.

## Adding another device

A single triode section provides `currents(plateV, gridV)` and `capacitance`.
Both voltages are relative to the cathode. Return plate and grid currents in
amperes, positive into the device. Supply the three interelectrode capacitances
in farads. The current function must be deterministic and tolerate trial voltages
outside the fitted region during the solve. Use a separate device type for
each characteristic family. Device data can be shared across channels.

Instantiate one `TriodeStage<Device>` per section and channel. Call `reset`
with the intended DC load before feeding audio. It returns the resting point.
Call `process` with voltages in volts and the actual simulation rate in Hz.
The plate voltage includes DC and inversion. Use the actual downstream load
and coupling network before comparing with an amplifier output. An invalid
step reports `valid == false` and holds the last accepted voltages.

The topology is a fixed cathode with a resistive plate load, resistive grid
bias and a series input capacitor. A zero input capacitance opens the input.
An ideal source drives the capacitor. The implicit solver includes grid current
and grid-to-plate feedback. Anode load, bias and supply belong to the circuit.
For another topology, reuse the device law with the corresponding nodal equations.
A moving cathode or a screen grid needs additional circuit nodes.

## ECC83 / 12AX7

The Tube type menu switches between the original 6P1 family and an
indirectly heated ECC83. Parameter 13 defaults to 6P1. Parameter 12 retains
the 6P1 circuit setting. A type change preserves normalized controls,
resets capacitor state and interpolates from the last audio sample for 5 ms.

### A — original ECC83

[JJ ECC83S](https://www.jj-electronic.com/images/stories/product/preamplifying_tubes/pdf/ecc83s.pdf)
provides the capacitances, typical rating and plate curves. The current
law extends the [Koren form](https://www.dafx.de/paper-archive/2010/DAFx10/MacakSchimmel_DAFx10_P12.pdf)
with a grid offset and low-voltage knee. Run `python tests/fit_ecc83.py`
from audio with NumPy and SciPy. It fits 40 positive-current curve samples
and the 250 V, −2 V nominal rating. On 21 held-out points the RMS error is
0.058 mA, with a 0.193 mA maximum. At the rating the fit gives 1.200 mA,
1.605 mS and 62.4 kΩ. These DC comparisons do not establish harmonic accuracy.

The fixed-bias simulation uses a 1 MΩ grid return, 33 kΩ stopper and
22 nF coupling capacitor. The plate drives a buffered 22 nF / 1 MΩ output.
At 250 V supply, −1.30 V bias and 100 kΩ load the simulated idle current
is 0.899 mA. The small-signal gain is about 58 before Rack scaling.
Use the same input scaling as the 6P1 and divide the inverted plate AC
signal by six before LEVEL. This is a fixed gain adjustment. The plate
lookup clamps to 0–300 V and grid to −6 through +2 V. Positive grid
current uses an estimated square law. The heater stays warm. No hum,
mechanical pickup or section mismatch is modeled.

### B — coupled ECC83

Parameter 14 selects A (0) or B (1, default). For a patch made before
parameter 14 existed, select A to recall the previous sound. Parameter
15 selects matched RSD-1 sections (0) or deterministic pairs (1–8).
Both sections in a pair mix currents from the same two fitted specimens
with slightly different weights. These weights are a design choice,
not a measured production distribution.

[Dempwolf and Zölzer, DAFx 2011](https://www.dafx.de/paper-archive/2011/Papers/76_e.pdf)
provide the RSD-1, RSD-2 and EHX-1 fits in Table 1. We tabulate the
softened power laws of equations 10–12 at 256 intervals per volt, clamped
to −8 through +12 V of effective drive. Plate current is cathode current
minus grid current with a zero floor outside the forward region. We omit
the numerical leakage offset across the 1 MΩ return and keep A's JJ
capacitances and external circuit. RSD-1 draws 18.76 µA at zero grid
voltage. A draws zero there. Changing the fit also changes plate gain.

#### Blocking test

Build and run `tests/ecc83.cpp` with C++17 from audio. At 96 kHz we use
the 4 V peak and three frequencies of Figure 9. We choose a rectangular
10 ms burst followed by 200 ms silence. Output is buffered plate AC
before Rack scaling. Shift is the extra voltage stored across the input
capacitor at burst end. Both models recover to within 1 mV by 200 ms.

| Hz | A min/max V | B min/max V | Peak grid µA A/B | Shift V A/B |
|---:|---:|---:|---:|---:|
| 500 | −99.9 / 92.3 | −97.6 / 81.3 | 50.97 / 55.57 | 1.710 / 1.897 |
| 1000 | −101.8 / 91.2 | −99.6 / 80.1 | 57.82 / 63.43 | 1.758 / 1.948 |
| 2000 | −102.9 / 90.5 | −100.7 / 79.4 | 61.92 / 68.11 | 1.777 / 1.967 |

Figure 9 shows a roughly −100 V first trough and a smaller positive
peak at 500 Hz. B reproduces this asymmetry more strongly. At 1 and
2 kHz the plotted excursions look more symmetric than B. Figure 8
uses cathode self-bias and omits our input coupling capacitor. Neither
the exact envelope nor raw traces are available here. This checks scale
and polarity only. The charge shifts are predictions of our fixed-bias
stage and cannot establish hardware accuracy or a lower waveform error.

## B — calibrated 6P1

The Circuit menu selects A (the original transfer below) or B (default).
The selection leaves all knobs unchanged. Earlier previews without a circuit
parameter load with B. Select A to recover the old transfer. The A/B patch
sets both circuits explicitly and uses their respective bias defaults.

B uses two tensor cubic B-splines for the square roots of plate and grid
current. Squaring the positive part prevents negative current. The plate
axis concentrates samples at the low-voltage knee. The real-time solver
reads bilinear tables sampled from these continuous functions. At 12 V,
330 kΩ and −10 dBu the direct fit gives 0.732% THD, the table 0.731%.
The table limits remain 0–30 V at the plate and 0–4 V at the grid.

The fit uses all 162 samples per current family from the original 6P1
tables, including extrapolated tails. RMS deviations at those knots are
0.304 µA for the plate and 0.087 µA for the grid. These are deviations from
the transcription, not an accuracy estimate for a physical device.
The fitted bias trim is 2.24466 V. At 12 V and 330 kΩ the resting grid is
2.019 V after the drop across the bias network. Matched JFET estimates
are 0.947 V pinch-off magnitude and 2.071 mA IDSS. Part numbers and
the factory trim are unknown.

The offline fit uses a quasi-static midband approximation with charge
balance, finite source impedance and an output load. It optimizes the
surface coefficients, trim and matched follower pair together. Page 6
gain estimates constrain the small-signal region. Broad gain penalties at
larger amplitudes are compression priors. Page 7 supplies approximate
THD+N samples digitized on the log scale. Individual H2 and H3 values
are unavailable there. Their penalties limit excessive harmonics relative
to total distortion. The independent fixture below was excluded from the fit.

Final results use the transient solver at 96 kHz, 1 kHz input, 330 kΩ
and H2 through H20. No noise generator or extra input pad was added.

| Supply | Input | Korg THD+N approx. | B THD | Role |
| --- | ---: | ---: | ---: | --- |
| 5 V | −15 dBu | 2.24% | 2.62% | held out |
| 5 V | −10 dBu | 4.51% | 4.74% | fit |
| 5 V | −8 dBu | 6.89% | 8.16% | held out |
| 12 V | −15 dBu | 0.36% | 0.34% | held out |
| 12 V | −10 dBu | 0.73% | 0.73% | fit |
| 12 V | −8 dBu | 1.08% | 1.12% | held out |
| 12 V | 0 dBu | 7.50% | 8.83% | fit |
| 30 V | −15 dBu | 0.47% | 0.47% | held out |
| 30 V | −10 dBu | 0.87% | 0.91% | fit |
| 30 V | −8 dBu | 1.16% | 1.16% | held out |

At 12 V the 100, 220 and 330 kΩ gains are 8.96, 12.67 and 14.09 dB.
The 220 kΩ case was held out. At 5 and 30 V, 330 kΩ, gain is 8.55 and
17.73 dB. The [independent measurements](https://diyaudiostore.com/products/korg-nutube)
remain a significant limitation. At 0.5 V RMS input and 2.5 V trim, B
produces 2.357 V / 5.97% at 12 V and 3.412 V / 2.47% at 24 V. At the B
default trim the corresponding figures are 2.441 V / 2.69% and 3.472 V /
2.33%. Matching the published 5% output levels at the B trim gives
5.60% at 3.10 V and 4.05% at 6.50 V. This is a separate comparison with
different input levels and cannot validate the original gain.

### Reproduce the fit

From audio with Python, NumPy, SciPy and a C++17 compiler, run the following
commands. The helper is an offline shared library loaded by ctypes. The
checked-in coefficients are sufficient to build the plugin.

```sh
g++ -std=c++17 -O3 -shared -fPIC tests/fit6p1.cpp -o build/fit.dll
python tests/fit6p1.py
```

Compare build/fit.inc to src/tubes/fit.inc before replacing coefficients.
Run `make test-tube-distortion` for the transient and held-out checks,
`make test-tubes` for DC and stress tests and `make test-hot-cathode`
for both models at Rack sample rates.

## A — original Nutube 6P1 calibration

The [6P1 data sheet](https://www.musikding.de/docs/datenblatt/nutube6P1.pdf)
provides the plate curves on page 3 and grid curves on page 5. The chart axes
and current names resolve the inconsistent symbols on page 1. The table
uses rounded samples, interpolated in plate voltage and then in grid voltage.
Inputs outside 0–30 V plate or 0–4 V grid use the nearest boundary. Strong
overdrive and operation near cutoff are provisional. The model assumes
nominal heating and omits the package shield, coupling between sections,
mechanical resonance, noise and device variation.

Run `make test-tubes` in audio with the Rack SDK configured, or run the
C++17 command from its Makefile directly. The test reproduces the page 1
Figure 2 bias trim, input capacitor, probe loading and buffered output filter.
The data sheet specifies 3.7–6.4 V/V at 1 kHz and 0.245 V RMS with 18.2 µA
resting plate current. The separate 12 V and 24 V diagnostics measure the
plate directly with ideal drive. These exclude the JFET buffers and output
network of the [application circuit](https://www.korgnutube.com/en/guide).
Their harmonic ratios cover orders two through five only. They are not a
calibration of the full pedal or an acceptance test for its distortion.

## Hot Cathode and the Korg Basic Circuit

Hot Cathode runs two independent copies of the page 6 audio path in
[basic.hpp](basic.hpp). R1 and R3 bias Q1 through the 100 nF input network.
Q1 drives the 10 µF coupling capacitor and the loaded grid. The implicit grid
solve includes R5 and the position-dependent source resistance of VR1.
Q2 drives C2 and the 100 kΩ output resistor. Both followers use 10 kΩ
source resistors. R9, the filament and C15 are at DC equilibrium on an
ideal 3.3 V rail. The drawing omits part numbers for Q1 and Q2. Both use a
square-law approximation with 4 mA IDSS and 1.5 V pinch-off magnitude.
The plate node includes an estimated 5 pF for wiring and Q2 plus the
documented shield capacitance. The sections have independent histories
and do not model mutual capacitance or mechanical vibration.

### Measurements

Run `audio/tests/basic.cpp` via `make test-tubes`. Use a 1 kHz sine, 96 kHz
simulation rate, 2.5 V unloaded bias and a 100 ms analysis window after
900 ms settling. The Korg gain notes do not specify the trimmer position.
These are circuit voltages measured before Rack gain staging.

| Supply | Plate load | Korg approximate gain | Model at 0.245 V RMS |
| --- | --- | --- | --- |
| 5 V | 330 kΩ | 9 dB | 5.99 dB |
| 12 V | 100 kΩ | 9 dB | 9.32 dB |
| 12 V | 220 kΩ | 13 dB | 12.88 dB |
| 12 V | 330 kΩ | 14 dB | 13.82 dB |
| 30 V | 330 kΩ | 17 dB | 17.62 dB |

At 12 V and 330 kΩ, the output at −10 dBu input is 3.82 dBu at 100 Hz
and 1 kHz, 3.27 dBu at 10 kHz and 2.10 dBu at 20 kHz. Page 7 shows
about 3.8 dBu at 1 kHz and less high-frequency loss. The simulated residual
is 2.15% at 1 kHz versus roughly 0.73% THD+N on the voltage plot. The
residual excludes DC and the fundamental. No noise generator is included.

[Independent measurements](https://diyaudiostore.com/products/korg-nutube)
report a lower gain. At 0.5 V RMS input and 330 kΩ, the published and
simulated results differ as follows.

| Supply | Published output and THD | Simulated output and residual |
| --- | --- | --- |
| 12 V | 1.35 V RMS, about 1% | 2.37 V RMS, 6.47% |
| 24 V | 1.8 V RMS, about 0.7% | 3.49 V RMS, 1.98% |

The published tests do not fully specify the device variation, bias probe
point or source and load conditions. These discrepancies remain unresolved.
The tests protect a reproducible baseline. They do not establish hardware
equivalence. The OD-S pedal adds other circuitry and is outside this model.

### Rack interface

At unity drive, divide Rack voltage by ten before entering the circuit.
The wet path inverts the plate signal back to positive polarity, doubles it,
filters out DC at about 5 Hz and applies LEVEL. Two-times oversampling
uses 32-tap linear phase FIRs. Delay dry audio by 15 host samples for MIX.
The ±12 V output limit is a Rack guard. The two brightness envelopes
follow simulated plate current with an approximately 18 ms time constant.
Run `make test-hot-cathode` with the Rack runtime to test the wrapper.

## Distortion diagnostics

Run `make test-tube-distortion` in audio. The standalone bench in
[distortion.cpp](../../tests/distortion.cpp) exercises one section before
Rack gain and filtering. It averages 100 coherent cycles of a 1 kHz sine
after two seconds of settling. THD is the RMS sum of H2 through H20
relative to H1. Percentages for individual harmonics use each node's own
fundamental. Output RMS includes H1 through H20. The published Korg plot
includes noise and gives no precise trim or measurement bandwidth.

At 12 V, 330 kOhm and 0.245 V RMS input, H2 rises from 0.036% at the
grid to 1.828% at the plate and 2.007% at the output. The dominant
curvature is in the loaded triode transfer. Direct evaluation bypasses
only the dense lookup table, retaining the original sparse source data.

| Change from Rack baseline | Gain dB | THD % |
| --- | ---: | ---: |
| Baseline, 96 kHz | 13.82 | 2.146 |
| Direct evaluation | 13.82 | 2.144 |
| 192 kHz | 13.82 | 2.151 |
| Limited centered grid slopes | 13.80 | 2.345 |
| Bias trim 2.0 V | 14.37 | 2.063 |
| Both changes | 14.31 | 0.933 |
| Both plus alternative followers | 14.50 | 0.938 |

The alternative uses centered derivatives limited to twice the smaller
adjacent secant magnitude, zero at extrema, for both current surfaces
along the grid axis. It preserves the sampled values. The trial followers
use 0.8 V pinch-off magnitude and 2 mA IDSS. These are exploratory
parameters. At 5 V with centered slopes and 2.0 V trim, changing only
the followers reduces THD from 18.52% to 4.26% and raises gain from 6.46
to 8.76 dB. The original Q2 runs out of headroom near the positive rail.
At 12 V and 0.775 V RMS input the full trial worsens THD from 10.98%
to 13.41%. At 30 V and 0.245 V it increases gain from 17.62 to 18.06 dB.

### Independent fixture sensitivity

A 2.5 V unloaded trim gives 2.185 V at the resting grid at 12 V.
Setting the resting grid itself to 2.5 V requires 3.046 V trim and raises
THD at 0.5 V input to 18.28%. This interpretation increases the discrepancy.

The trial at the reported 0.5 V input gives 3.58% at 12 V and 1.37% at
24 V. Halving the drive to 0.25 V gives 1.325 V / 0.96% and 1.846 V /
0.76%, close to the independent low-level examples above. This changes
both trim and input conditions. There is no evidence for a 6 dB pad.
At the independent 5% output landmarks, matching output RMS by bisection
gives 9.91% at 3.1 V and 6.32% at 6.5 V. A fixed input scaling cannot
repair the distortion versus output curve. Keep these variants on the
bench. A further fit should constrain plate and grid current jointly,
include the low-plate-voltage knee and test held-out output levels and
load resistances before changing the Rack defaults.
