#!/usr/bin/env bash
set -euo pipefail
mkdir -p dep/pipewire
cd dep/pipewire
# The VCV Linux cross-toolchain has no media headers. Only extract
# headers, keeping the runtime libraries optional on the user's system.
headers() {
    local file=${1##*/}
    curl -fsSL --retry 3 "https://archive.ubuntu.com/ubuntu/pool/main/$1" -o "$file"
    echo "$2  $file" | sha256sum -c -
    # All five pinned archives use zstd, already required by Rack packaging.
    ar p "$file" data.tar.zst | zstd -dq | tar -xf - "${3:-./usr/include}"
}
# EGL includes khrplatform.h. Keep the SDK's own GL headers.
headers libg/libglvnd/libgl-dev_1.4.0-1_amd64.deb 6cda0891ca38204ab3a9a2a9279ecb99989ab100d6e48101306efce28f0759a2 ./usr/include/KHR
headers libg/libglvnd/libegl-dev_1.4.0-1_amd64.deb 2a1f5391086b08e84eafdc60243e49795e6182c3fe170b28c8abc4cd7026a2b1
headers m/mesa/libgbm-dev_23.2.1-1ubuntu3.1~22.04.4_amd64.deb 5a57775a3f82f17fc98e91fe0b7718a49b2863eb8850b025eb82c5ac6b7db487
headers p/pipewire/libpipewire-0.3-dev_0.3.48-1ubuntu3.2_amd64.deb fe0d3c5a5a058d62940bdf74184066b8b72fc57c07f5d83ac695bfac5b8b97d7
headers p/pipewire/libspa-0.2-dev_0.3.48-1ubuntu3.2_amd64.deb 0de7aefcae02f630b6ee8a9be32f825b6a08668a4a2dcca554fa49b7bd5d23bc
