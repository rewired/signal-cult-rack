#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p target
# As on Windows, isolate multicast discovery so the engines must use the bridge.
sed 's/constexpr uint16_t discoveryPort = 53549;/const uint16_t discoveryPort = uint16_t(std::atoi(std::getenv("PROBE_PORT")));/' ../src/network.cpp > target/network.cpp
grep -q PROBE_PORT target/network.cpp
if [[ $(uname) == Darwin ]]; then
    export PKG_CONFIG_PATH="$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix jansson)/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
fi
c++ -std=c++17 -pthread -I../src probe.cpp target/network.cpp ../src/crypto.cpp $(pkg-config --cflags --libs jansson openssl) -o target/probe
SC_TEST_PROBE="$PWD/target/probe" cargo test --locked --release --lib -- --include-ignored --nocapture
