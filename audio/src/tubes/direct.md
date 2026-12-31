# 300B Class A1 reference

[Western Electric's 300B specification](https://www.westernelectric.com/300b/)
defines the full-swing test as a sine with peak voltage equal to the magnitude
of the negative grid bias. The
[WE 300A/300B table on page 4](https://www.worldradiohistory.com/Archive-Catalogs/Suppliers/VWXYZ/Western-Electric-Vacuum-Tube-Data-300A--300B-7-pages.pdf#page=4)
provides the reference values. These are typical manufacturer figures with
rounded operating voltages. There are no new hardware measurements here.

## Reproduction

From `audio`, run `python tests/fit_direct.py --check-header` with NumPy,
SciPy and g++ on PATH. The optional flag compiles the production header,
checks 82,181 voltage pairs against the frozen fitted equation, verifies
monotonicity and confirms that the screen input never affects a triode.

The curve uses a softened three-halves law. Effective drive and smoothing
width vary with plate voltage. A factor of Ua/(Ua + 2 V) forces the current
to vanish at zero plate voltage. The model uses the AC filament midpoint
reference and returns amperes. It ignores the instantaneous heater gradient.
For the WE DC filament convention with both returns at the negative end,
the manufacturer specifies reducing the magnitude of the bias by 3.5 V.

The fit uses 16 DC points and nine full-swing rows plus the nominal slopes
at 300 V and −61 V. A Newton solve sets the mean plate voltage to the supply,
with the AC component of plate current flowing into an ideal primary load.
The residual uses the fundamental power and harmonic amplitude ratios
relative to the fundamental. Optimization uses 128 phases per cycle.
The final check uses 2048. The 350 V and 450 V rows are all excluded
from optimization. Validation uses the same published table, so it tests
interpolation and extrapolation within one reference family.

| RMS error | Initial | Fitted |
|---|---:|---:|
| DC fit, 16 points | 1.48 mA | 1.25 mA |
| DC held out, 7 points | 1.49 mA | 1.70 mA |
| Power held out, 27 rows | 0.276 W | 0.210 W |
| H2 held out, 27 rows | 4.43 dB | 0.77 dB |
| H3 held out, 27 rows | 3.11 dB | 1.92 dB |

The harmonic improvement costs 0.21 mA of held-out DC accuracy. The largest
held-out H3 error is 5.28 dB at 250 V, −55 V and 4.5 kΩ. At 300 V and
−61 V the model gives 60.27 mA, 5.51 mS and 701 Ω against 60 mA, 5.5 mS
and 700 Ω.

## Load sweep at 350 V and −74 V

The model idles at 60.25 mA against a nominal 60 mA. Values below are
manufacturer / simulation. Drive is 74 V peak.

| Load | Fundamental W | H2 dBc | H3 dBc |
|---|---:|---:|---:|
| 2 kΩ | 10.2 / 10.26 | −21 / −21.29 | −30 / −30.09 |
| 3 kΩ | 8.3 / 8.55 | −26 / −26.28 | −38 / −37.25 |
| 4 kΩ | 7.0 / 7.19 | −30 / −29.74 | −44 / −43.82 |

These figures test the static valve and ideal midband load only. The
positive-grid continuation, driver current, magnetic saturation, supply
sag and recovery times have no calibration from this A1 test. Simulated
positive-grid behavior remains an extrapolation. A 300B has no screen grid.
