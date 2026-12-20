#!/usr/bin/env bash
# Run in a private dbus-run-session with DISPLAY set.
set -euo pipefail
root=$PWD
dir=$(mktemp -d)
export XDG_RUNTIME_DIR="$dir"
cd "$dir"
pipewire >pw.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
for i in {1..100}; do [[ -S pipewire-0 ]] && break; sleep .05; done
wireplumber >wp.log 2>&1 &
manager=$!
trap 'kill "$manager" "$server" 2>/dev/null || true' EXIT
sleep 1
run_pair() {
    mkdir "$1"
    (cd "$1"
     if [[ "$1" == mixed ]]; then
         SC_PIPEWIRE_SHM=1 "$root/build/pipewire-test" receive "SC.Test" &
     else
         "$root/build/pipewire-test" receive "SC.Test" &
     fi
     rx=$!
     "$root/build/pipewire-test" send "SC.Test" &
     tx=$!
     sleep .5
     pw-link -l
     wait "$rx" || { pw-dump | grep -E 'SC.Test|SignalCult|error' || true; exit 1; }
     wait "$tx")
}
trap 'tail -n 12 "$dir/pw.log" "$dir/wp.log"' ERR
set -E
SC_EXPECT=SHM SC_PIPEWIRE_SHM=1 run_pair forced
SC_TEST_EGL=1 SC_EXPECT=SHM run_pair mixed
if [[ -n ${SC_REQUIRE_DMABUF:-} ]]; then
    SC_TEST_EGL=1 SC_EXPECT=DMA-BUF run_pair dma
else
    SC_TEST_EGL=1 run_pair automatic
fi
