#!/usr/bin/env bash
set -euo pipefail
mkdir -p dep/pipewire
if ! pkg-config --exists libpipewire-0.3 egl gbm; then
    # The shared native job has an Ubuntu SDK but no media development packages.
    # Extract headers from the configured signed repositories without installing.
    if [[ ${GITHUB_ACTIONS:-} != true ]]; then
        echo "Install libpipewire-0.3-dev libegl-dev libgbm-dev and pkg-config or build with PIPEWIRE=0" >&2
        exit 1
    fi
    (cd dep/pipewire
     apt-get download libpipewire-0.3-dev libspa-0.2-dev libegl-dev libgbm-dev
     for deb in *.deb; do dpkg-deb -x "$deb" .; done)
fi
touch dep/pipewire/.ready
