# EL84 and EL34 calibration

Run `python audio/tests/fit_pentodes.py` from the plugin root with NumPy and
SciPy (tested with SciPy 1.15.3). The script reads the µTracer archive into
memory and verifies the data file digest. Use `--zip path/to/EL84_Vs_300V.zip`
to repeat offline. No trace files or third-party simulator source are bundled.

## Data

* [µTracer EL84 trace](https://www.dos4ever.com/uTracer3/EL84_Vs_300V.zip)
  from the [load line tool](https://www.dos4ever.com/uTracer3/uTracer3_pag16.html).
  One device, 465 pulsed samples, 15 grid voltages from −14 to 0 V,
  actual screen 293.09–300.60 V. Each point uses its recorded voltages.
* [Philips EL84](https://sm0vpo.com/_pdf/tubes/EL84.pdf#page=2) and
  [Philips EL34](https://r-type.org/pdfs/el34-1.pdf#page=2), January 1969,
  page 2 for each DC anchor and AC comparison. For EL34 we also read 108
  approximate Ia points by hand from p. 6 at 250 and 360 V screen, plus
  12 approximate Ia/Ig2 pairs from p. 5 at 250, 375 and 425 V screen.
  The plotted curves and nominal values do not coincide precisely.

## Static fit

The same empirical law serves both pentodes. A smoothed three-halves law
sets an emission scale. Separate rational transitions capture a sharp
low-voltage knee and a wider shoulder in both currents. One bounded
correction in effective drive adjusts curvature around the working region.
The fit preserves monotonic plate current vs plate voltage. It cannot
reproduce negative differential resistance or resolve individual
secondary-electron trajectories. For EL34, the low-plate-voltage screen
surge is extrapolated from the form of the model. The sparse transfer
readings alone cannot determine it.

Bounded nonlinear least squares minimizes weighted current residuals and
includes the two idle currents, transconductance and plate conductance at
the nominal bias. Every fifth row, starting at row zero, is excluded from
the optimizer. Errors are RMS mA in Ia / Ig2 order. The split checks
interpolation within these data, not generalization to another specimen.

| Device | Excluded rows with Ia / Ig2 | Initial | Fitted | Training, fitted |
|---|---:|---:|---:|---:|
| EL84 | 93 / 93 | 4.57 / 5.75 | 1.39 / 0.82 | 1.60 / 1.07 |
| EL34 | 24 / 2 | 37.78 / 5.67 | 12.29 / 3.05 | 10.61 / 1.59 |

At −6 V grid, the EL84 measurement at 290.09 V plate / 298.4 V screen
gives 104.27 / 11.81 mA, compared with 103.9 / 11.8 mA calculated.
At 2.71 / 295.97 V the measured 40.27 / 43.49 mA compare with 37.2 /
44.6 mA. The latter is a pulsed knee sample.

At 250 V plate and screen, computed idle values are 48.04 / 5.50 mA,
10.83 mS and 34.87 kΩ at −7.3 V (EL84), and 99.49 / 14.90 mA,
11.37 mS and 15.62 kΩ at −13.5 V (EL34). Control grid drive saturates
at zero in this device model. The external circuit handles G1 loading.

## AC comparison

The Python fixture solves the instantaneous load line over a sine period
with 512 phases, iterating the load line offset until mean plate voltage
is 250 V. Screen voltage stays at 250 V and bias stays fixed. Entries
show calculated / published values. Power uses the fundamental. The
EL84 data sheet specifies fixed bias for power and distortion, so its
mean driven currents are indicative comparisons only. Acceptance bounds
in the script track regressions and are not instrument tolerances.

| Device, load, RMS drive | Fundamental W | THD % | H2 % | H3 % | Mean Ia mA | Mean Ig2 mA |
|---|---:|---:|---:|---:|---:|---:|
| EL84 5.2 kΩ 4.3 V | 5.89 / 5.7 | 10.06 / 10 | 3.76 / 2 | 8.66 / 9.5 | 52.11 / 49.5 | 10.73 / 10.8 |
| EL84 4.5 kΩ 4.4 V | 6.00 / 5.7 | 10.64 / 10 | 7.00 / 5 | 7.27 / 8 | 54.00 / 50.6 | 10.04 / 10 |
| EL34 2 kΩ 8.7 V | 9.16 / 11 | 9.70 / 10 | 4.74 / — | 8.40 / — | 103.17 / — | 25.13 / — |

The EL84 overpredicts H2 even when THD is close. The EL34 underpredicts
fundamental power by about 17%. As an additional check, the EL34 page 4
push-pull idle conditions imply 332.5 V plate, −22.49 V grid and 341.7 V
screen relative to the cathode. The static fit gives 80.87 / 12.21 mA
per device versus 75 / 11.5 mA. All these checks concern the device and
its ideal midband load. They do not measure burst recovery, supply sag,
transformer loss, or the complete Rack signal path.
