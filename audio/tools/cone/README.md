# CONE listening lab

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Standalone mono experiment. No Rack SDK, plugin registration, audio device or network access required.
Use C++17 and Python with NumPy and SciPy. From the repository root run `python assemble.py check`.
Then run these commands from `audio/tools/cone` with MinGW on Windows.

```powershell
New-Item -ItemType Directory -Force out
g++ -std=c++17 -O3 -march=native -Wall -Wextra -static lab.cpp -o out/cone.exe
./out/cone.exe | Tee-Object -FilePath out/bench.csv
python listen.py
```

On Linux or macOS build to `out/cone` without `-static`. Use a local build for each CPU.
The lab overwrites its generated files under `out/`. Open `out/CONE.html` in a browser.
The self-contained player uses seven simultaneous, phase-aligned sources with short gain ramps.
The dry path compensates 16 samples of FIR latency. The driver phase response remains audible.
Each eight-second loop contains two seconds each of kick transients, filtered noise bursts,
an 82 Hz band-limited saw and a logarithmic sweep. Full-loop RMS matching preserves
level differences between sections. It does not guarantee equal perceived loudness.
`comparison.wav` concatenates all seven paths in button order.

## Model

Pass a fixed Driver in SI units to Speaker<1> or Speaker<2>. Call process once per host sample
with terminal voltage. The return value is relative acoustic output with arbitrary gain.
This prototype expects finite, bounded input and physically sensible fixed parameters.
Do not connect its raw numerical output directly to an audio device.

The 18 g driver has a nominal undamped resonance of 82.19 Hz. At the predicted midpoint
let r be displacement divided by the 3 mm reference stroke. The suspension force is
K x (1 + 0.55 r² + asymmetry r), and the force factor is Bl / (1 + 0.38 r²).
The same force factor couples current to force and velocity to back EMF. Freeze both
coefficients over one implicit midpoint step. The thermal state integrates winding loss
with first-order cooling. Its default time constant is 12 s. The separate thermal test
uses 2 s. The 2× path uses a 33-tap halfband filter before and after the transducer.
The public mechanical state is taken inside that path before decimation.

The acoustic approximation combines acceleration, six fixed signed bandpass modes and
two smoothing poles. It ignores spatial radiation, enclosure, mechanical stops and
microphone response. Driver coefficients and modal weights are illustrative.
The model is neither fitted to measurements nor qualified for live parameter modulation.
The script checks static displacement, free decay, finite stress response, small-signal
amplitude against the continuous transfer function, harmonic growth and thermal recovery.
It does not establish an alias rejection guarantee.

## Reading the results

The benchmark times a single live voice with heat enabled and a precomputed 82 Hz plus
2317 Hz input. Two warm-ups precede 21 runs of four seconds of samples per configuration.
The CSV reports median and nearest-rank p95 of run averages in ns per host sample.
Core percent equals median ns times host rate divided by 10 million. These wall-clock
estimates include loop and checksum overhead and exclude file I/O, UI, CV, Rack scheduling
and initialization. They are not worst-case callback times.

The drive sweep measures the final second of a 1.25 s sine with heat disabled.
THD uses harmonics 2 through 10 of the acoustic output. Displacement is peak absolute
excursion sampled at host rate. The 35 V setting deliberately exceeds reference stroke.
Use that point to probe the model limits, not to predict real driver performance.

## AMP + CONE

After building the speaker lab, run the following in the same folder.

```powershell
g++ -std=c++17 -O3 -march=native -Wall -Wextra -static amp_lab.cpp -o out/amp.exe
./out/amp.exe | Tee-Object -FilePath out/amp-bench.csv
python amp_listen.py
```

Open `out/AMP-CONE.html`. The two stages run at twice the host rate with their own
halfband filters. Dry, Pre, Power and Bypass compensate missing FIR delays.
The eight-second stimuli and full-loop RMS matching follow the speaker lab above.
Use `out/amp-levels.csv` for the unmatched 82 Hz measurements. Travel is peak absolute
displacement. The Power tap is the internal source voltage before series resistance.

AMP is a behavioural model with a 42 Hz input high-pass, biased saturator, 12 Hz
coupling high-pass, three bands split at 240 and 1800 Hz and a soft-limited power stage.
Drive is 2.4, master is 1.25, and the nominal rail is 24 V. These are exploratory
values. There is no calibrated tube circuit, output transformer or microphone.

Linear and CONE share the identical amp signal. Only suspension and motor nonlinearities
change. Load adds 1.5 ohms to the electrical solve while keeping external losses out of
the thermal integrator. Sag reduces the available voltage using an envelope of prior
voice-coil dissipation with 12 ms attack and 180 ms recovery. This approximates load
dependence without simulating a rectifier. Hot enables winding heating from a cold start.
The Bypass path uses the original direct 16 V peak test on the nonlinear speaker.
The benchmark runs the isolated amp at a fixed 10 W envelope input and the complete rig
with actual feedback, series resistance, sag and heat. It excludes Rack and UI costs.
