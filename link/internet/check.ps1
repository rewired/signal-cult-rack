$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$build = New-Item -ItemType Directory -Path (Join-Path target ([guid]::NewGuid().ToString()))
$env:SC_TEST_PROBE = Join-Path $build.FullName "probe.exe"
# Separate discovery domains prevent the two engines from taking a local shortcut.
(Get-Content ../src/network.cpp -Raw).Replace('constexpr uint16_t discoveryPort = 53549;', 'const uint16_t discoveryPort = uint16_t(std::atoi(std::getenv("PROBE_PORT")));') | Set-Content "$build/network.cpp"
if (!(Select-String -Quiet -SimpleMatch 'PROBE_PORT' -Path "$build/network.cpp")) {
    throw 'The probe must use independent discovery ports'
}
g++ -std=c++17 -I../src probe.cpp "$build/network.cpp" ../src/crypto.cpp -ljansson -lws2_32 -liphlpapi -lbcrypt -o $env:SC_TEST_PROBE
if ($LASTEXITCODE) {throw 'Probe build failed'}
cargo test --target-dir "$build/cargo" --locked -- --include-ignored --nocapture
if ($LASTEXITCODE) {throw 'Interop failed'}
