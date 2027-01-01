# Luma analog prototype

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Use the isolated Windows test profile with VCV Free and the combined Signal Cult plugin. Start at 48 kHz. Leave the existing Scan row, Level and Raster choices available for older patches. The prototype uses new entries in the same menus.

## Vector and distance outputs

1. Set Shape to Circle, radius 0.6, aspect 1. Connect VEC to Vector Render and a polyphonic meter in parallel. After warm-up, sample one complete 1,296-sample cycle. Expect two channels with a radius of 3 V within 0.003 V, starting on positive X and reaching positive Y a quarter cycle later. Account for Rack's one-sample cable delay.
2. Connect Vector Render DIST to SDF Boolean and a meter in parallel. Repeat with Distance Field DIST feeding Color Ramp. Expect one channel, negative near the middle of the centered circle and positive at the corners. The edge crossing may fall between samples. Confirm both signs and a ±5 V bound. The 16-channel image outputs should remain live.
3. Run the standalone C++17 test in vector_scan.cpp for clipping, placement, disjoint paths and empty scenes. Check the existing luma_codec.cpp alongside it.

## Geometry returns

Run video/tests/luma_rack.ps1 -Geometry with the combined QA build, Fundamental and FFmpeg. Use the same command without the switch for the original picture tests.

- Right-click an existing VEC or DIST input. Auto keeps native connections intact, including vector styles and IDs. A conventional Rack output selects the voltage decoder. Scan keeps its own audio-rate inputs.
- For XY, patch Shape through a polyphonic VCV VCA into Vector Render. At half gain, a circle of radius 0.6 should render with radius 0.3. X and Y are channels 1 and 2. A closed contour is filled. Open XY draws a stroke. In pen mode, channel 3 starts a stroke at 1 V and ends it at 0.1 V. The gate uses the same thresholds at all voltage ranges. Two channels alone cannot carry separate pen lifts, object IDs or original styling.
- For DIST, patch Vector Render DIST through a VCV VCA into SDF to VEC. At half gain the signed values halve around the same zero contour. Auto uses the 48 � 27 mono scan. Choose RAW 16 or Distributed explicitly for matching 16-channel external data. The DIST sender remains mono. Interpolation is linear.
- A scan spans 1,296 samples (27 ms at 48 kHz). Choose Extra delay of 1 sample for one additional cable in a zero-latency path. Account for fixed processing delays separately. Compare the last live frame with detached replay after removing the modules. A take starts without pre-roll.
- At 100% in Light and Dark, verify the checked option, submenu arrows, undo, redo and patch recall. No panel geometry changes are required.

### Local verification

Rack 2.6.6 on Windows x64, 48 kHz, RTX 2070. The isolated test host verified half gain on the VEC radius and signed DIST samples, repeated XY reads, open paths, pen hysteresis, mono rejection, disconnect and native reconnection. The final live and detached replay frames matched exactly in both chains. An additional Rack fixture returned a two-channel contour through VCA, Split, Merge, Vector Render, a second VCA and SDF to VEC. Light and Dark menus at 100%, undo, redo and serialized mode restoration passed. The original Luma suite passed separately.

Pending coverage includes other platforms, per-module bypass behavior, external 16-channel DIST sources and a full example sweep. Update the manual and captures during the next documentation pass.

## Picture round trip

1. Patch Pattern into Luma Probe's video input. Connect AUDIO to SIGNAL on Luma Drive and its video output to Monitor. Keep SYNC disconnected. Set both modules to RAW 16 and Drive to ±5 V with Extra delay at 0. Expect a 192 × 108 grayscale image. A scope on AUDIO shows brightness as voltage.
2. Select Distributed on both. Channel 1 carries the mean of a 4 × 4 pixel block. The other 15 channels carry 14 independent detail values with a sum of zero. The decoder drops one checkerboard component per block. Mono 48 explicitly transfers only the block averages at 48 × 27.
3. Insert VCV Split and use its first output, then try VCV Sum instead. Set Extra delay to 1 for either path. Distributed should give the same mono picture within rounding error if there is no clipping or other processing. In RAW 16 the first channel is the top left pixel. For a true unscaled RAW sum select Sum ÷ 16. The receiver cannot infer prior clipping or reliably distinguish an arbitrary sum from a single channel.
4. Insert a polyphonic VCF instead. Adjust cutoff and compare RAW 16 and Distributed. Add one delay sample per additional cable and compensate fixed DSP delay as needed. A single delay cannot correct frequency-dependent shifts. Nonlinear processors can change the detail sum.
5. The CV output gives block mean brightness at 0–10 V. Connect it to SIGNAL with Drive set to 0–10 V. SYNC OUT supplies a frame pulse for observation. The new modes use the Rack engine sample index and ignore SYNC IN. The three scan controls apply to Scan row only.

One frame spans 1296 samples, giving 37.04 scans/s at 48 kHz. The renderer may repeat or skip whole scans. Intermediate channel counts other than 16 use channel 1. Zero volts on a bipolar input is mid-gray.

## Oscillators

Patch VCV VCO SIN directly to Drive SIGNAL. Set Adaptive, ±5 V and a resolution of 1280 × 720 or 3840 × 2160. Connect Drive to Monitor. A Format Master overrides the local resolution. Sweep around 1 kHz, try pulse, mix two oscillators or use FM. Compare Waveform and Phase for fixed reconstruction methods. Adaptive reports the current method on the panel. It uses channel 1 with a 384-sample window, a 48-sample hop and 216 samples of padding at each end. UHD is a rendered interpretation of the signal. Fast transitions can switch methods visibly.

## Verification

Compile luma_codec.cpp with C++17 and assertions enabled. Build video/build/qaVideo.dll in the assembled Windows workspace and run video/tests/luma_rack.ps1. The QA host feeds synthetic blocks into the Probe frame queue, simulates cable latency and checks the rendered Drive pixels. Routes 0–5 cover mono, RAW, Distributed, Distributed first channel, Distributed sum and RAW sum. UHD checks cover texture dimensions and contrast. Test the live source readback, actual third-party modules, processor delay and sustained frame rate separately before release.

## Integrated jack prototype

The live Rack model now transmits the analog raster on connected IMAGE, MASK and CHANNEL outputs in parallel with native video. DIST and VEC retain their dedicated formats. The scope reads the actual cable, without a separate probe. Connected output jacks run a GPU readback pass on the UI thread, so budget for additional rendering work and frame latency. Recorder captures incoming analog samples at the boundary of the native graph.

Right-click an IMAGE, MASK or CHANNEL output jack to select Distributed (default), RAW 16 or Mono 48. A single output sends the same voltages to all branches. For simultaneous comparisons, fan the original image out to two neutral Grade instances and set their output modes independently.

Right-click an input jack to select Auto, an explicit raster decoder or one of the oscillator reconstruction modes. Auto uses the native route for directly connected video jacks. Ordinary cables with 16 channels select Distributed and other channel counts use adaptive reconstruction on channel 1. Select the input mode explicitly for RAW 16 and for mono raster signals. An explicit input mode also forces the analog route between native video jacks. The voltage range and extra delay settings apply to the analog path. Defaults are ±5 V and zero additional samples. A Format Master controls oscillator reconstruction size, which otherwise defaults to 1280 × 720.

Check a parallel scope against the monitor input sample for sample. The RAW block mean must equal the first Distributed channel, and an attenuated RAW sum (1/16) must match the unity Distributed sum. Measure at least two complete frames after startup. Recheck native color with the direct monitors in Auto and connect a mono VCO directly to an Auto input. Use the isolated profile for this prototype because the plugin ID is shared with the public version.

### Output scheduling and cache checks

Each connected analog output starts at most one raster transfer per 1,296 engine samples (37.04 scans/s at 48 kHz). The UI can poll a pending asynchronous read on intervening ticks. A nonzero source version identifies unchanged content and allows the sender to skip readback. With an unknown version, the sender still reads the raster and compares the pixels before encoding. The engine repeats the last complete raster until another one is available. The 16-channel voltage writes still run at audio rate.

For a regression check, freeze Pattern, capture all 1,296 samples on every channel, advance ten UI frames and compare the next aligned scan sample for sample. Change and restore the frequency, then switch from Distributed to RAW, Mono and back. Verify that the restored Distributed scan matches the original and that Mono matches its first channel. With motion enabled, check successive scans at 44.1, 48 and 96 kHz. For performance tests, log the mean and 95th percentile of the full window time separately from the UI step and engine times. Include moving and static sources because they exercise different cache paths.

### GPU cable encoder

Integrated jacks sample the same 192 × 108 normalized luminance target as the CPU reference. A GLSL 1.20 pass writes four RGBA32F texels per block into a 192 × 27 target. Each group of four adjacent texels contains 16 cable voltages in order. The first output row corresponds to the top of the source. Distributed uses the CPU codec's coefficient matrix and scale. Mono uses the mean on channel one. RAW preserves the four source rows. The audio thread reads complete pictures and never calls GL.

Compare a frozen Pattern at multiple shapes and frequencies against the CPU reference. Capture all 1,296 samples in each mode, including negative values and individual channel order. Require finite values and less than 10 µV absolute error at every sample. Check that the Distributed sum, Distributed first channel and RAW mean match Mono. Change modes while a read is pending and verify that the previous mode is never published as the new one. Check for the GPU fallback warning before attributing timings to the shader. If shader initialization or floating-point target creation fails, that jack uses the CPU encoder. A missing asynchronous transfer path still allows synchronous readback.

### Shared Kit integration

Include `<sc/port_lanes.hpp>` for optional sample streams on existing Rack jacks. `sc::WithPortLanes<Base, VideoPorts>` keeps the original module base, including Plate settings and CV bank behavior. Register the concrete module through `createPortModel` so `sc::LivePortModule` runs the lane ticks after the original DSP. The UI or initial patch load creates each lane once. The engine traverses published lanes without allocating or calling OpenGL. The module owns all lanes until teardown. Keep the receiver, sender, mode selection and GPU resources in Video. VEC reconstructs paths directly. DIST reuses the raster decoder with a signed midpoint. Audio and Link do not need a luminance codec.

Check Plate 8P with preview enabled, bypassed and re-enabled. Compare a native source, VCF, Wave Folder, Split channel one, Sum, oscillator, RAW and Mono. Save and reopen a patch with explicit jack settings and verify the Plate text and preview state alongside the analog settings.

### Analog takes

Recorder stores the samples after the external processor, together with the starting rack phase. Offline playback uses a detached Luma Drive decoder for each analog boundary. Native routes remain editable graph nodes in the take. External processors need no replay instance. Their captured output is fixed. Changing a recorded jack setting invalidates the running take. A continuously changing 16-channel lane at 48 kHz can add roughly 3.3 MB/s before filesystem overhead.

There is no pre-roll. Expect black until the first complete raster or analysis window is available. The final image uses project fit when the chain preserves the small raster. Use a build with analog take support for playback.

Run `video/tests/luma_rack.ps1` with the combined QA probe and VCV Free installed. Pass `-Fundamental` to select another local VCV Free directory. It exercises a 16-channel boundary, a forced mono route with three samples of extra delay and an oscillator input through Warp. Each take begins at sample 711. The test removes the live modules before decoding and checks four exported frames, the stored phase and the mono image alignment.

The real cable tests run 8,000 samples per take with the Rack engine under test control. Compare Pattern into a second Pattern's Frequency CV, VCV VCO into Adaptive Luma Drive, VCO through VCF into Recorder, and Pattern into Distributed Luma Drive. Remove each chain before opening the take. Require a nonzero input signal, four exported frames, the expected phase for synchronized inputs and a nonblack final image. The lifecycle test also starts two receivers without a render request, replaces a cable between UI steps and checks sender disconnection and reconnection.
