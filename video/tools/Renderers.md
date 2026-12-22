# Offline renderer checks

Use a Windows x64 MinGW64 shell with PowerShell 7, Rack 2.6.6, the matching SDK, Python with NumPy, FFmpeg and ffprobe. The MP4 exports require HEVC NVENC with 10-bit 4:4:4 support. Run commands at the project root with `$sdk` set to the SDK directory. Keep jobs local. The graph host loads native plugins from your Rack profile, so use only trusted patches and plugins. The shipped plugin needs neither test host.

## Graph capture

Install the plugin dependencies listed in the [visual manual](https://rewired.github.io/signal-cult-rack/video/) including Signal Cult Audio 0.0.9 or later. Each job requires a new directory. Its Rack profile, recordings and exports stay there.

```powershell
./tools/build_graph.ps1 -Sdk $sdk
./tools/render_graph.ps1 -Job ./build/run-a -Patch './docs/vespers/Blacker Vespers.vcv'
./tools/render_graph.ps1 -Job ./build/run-b -Patch './docs/labyrinth/The Architecture of Silence.vcv'
python tests/check_graph.py ./build/run-a ./build/run-b
```

The host starts PatchMaster, captures ten seconds of stereo audio and video controls at 48 kHz and renders 240 frames at each resolution. Use `-Seconds` for another duration or `-Modes capture` for a take without export. To render an existing job omit `-Patch` and use `-Modes 1080p,4k`. The checker compares wiring, frame timing, changing pixels, audio alignment and both decoded channels. Use a fixed graph with exactly one Recorder. Live sources, rewiring during capture and feedback from rendered video into audio are outside the test.

## Take Lab

Take Lab is a separate fixed Pattern → Feedback experiment. Its V1 files are specific to this tool. The test build registers the extra module only in a temporary profile. The eight-module test patch uses [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue), [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto) and Core Audio 2 with no selected device. Shift+1 goes to Transport next to Take preview. Shift+5 goes to Echo.

```powershell
./tests/build_take.ps1 -Sdk $sdk -Test
./tools/build_renderer.ps1 -Sdk $sdk
python tests/take_patch.py
./tests/run_take.ps1 capture
$cap = (Get-ChildItem build/qa-capture-* -Directory | Sort-Object CreationTime -Descending | Select-Object -First 1).FullName
$file = (Get-ChildItem -LiteralPath $cap -Filter '*.sctake').FullName
./tests/run_take.ps1 play -Reference $file -UiFps 30
$play = (Get-ChildItem build/qa-play-* -Directory | Sort-Object CreationTime -Descending | Select-Object -First 1).FullName
python tests/check_take.py $cap $play
$env:Path="D:/Program Files/VCV;$env:Path"
./build/take_render.exe $file verify "$cap/frames.rgba16f"
./build/take_render.exe $file 1080p "$cap/1080p.mp4"
./build/take_render.exe $file 4k "$cap/4k.mp4"
python tests/check_export.py $cap "$cap/1080p.mp4" "$cap/4k.mp4"
```

Expect 240 matching RGBA16F frames at 320 × 180, 480,000 matching stereo sample pairs and three reset edges. Comparisons at larger sizes use decoded timing, image changes and audio correlation. For manual playback build again without `-Test`, then run `./tests/run_take.ps1 manual`. Select an audio device at 48 kHz and start RUN. Move Rings frequency while recording. After ten seconds select REPLAY and press RUN again. Changes to Rings no longer affect the recorded output. RST cancels the current pass. For external sound disable TEST TONE and connect L/R.
