#!/usr/bin/env bash
# Prepares Ubuntu 24.04, in the cloud or elsewhere, for building and testing H-Hour. Safe to run again.
# System packages come from Ubuntu, the compiler from PyPI, raylib from its own repository; the last two at fixed versions.
# "setup.sh raylib" fetches only the source of raylib.
set -euo pipefail
T="${TOOLCHAIN:-$HOME/.gc-toolchain}"
RAYLIB=c1ab645ca298a2801097931d1079b10ff7eb9df8   # the commit of raylib 5.5
mkdir -p "$T"

if [ "$(git -C "$T/raylib-src" rev-parse HEAD 2>/dev/null)" != "$RAYLIB" ]; then
    git init -q "$T/raylib-src"
    git -C "$T/raylib-src" fetch -q --depth 1 https://github.com/raysan5/raylib.git "$RAYLIB"
    git -C "$T/raylib-src" checkout -q FETCH_HEAD
fi
[ "${1:-}" != raylib ] || exit 0

# Xvfb is a screen without a monitor, Mesa draws without a graphics card.
packages=(clang xvfb libgl1-mesa-dri libglx-mesa0 libgl1 libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev fonts-noto-core python3-venv git zip)
missing=()
for p in "${packages[@]}"; do dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q 'ok installed' || missing+=("$p"); done
if ((${#missing[@]})); then
    sudo=$([ "$(id -u)" = 0 ] || echo sudo)
    $sudo apt-get update -qq
    $sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends "${missing[@]}" >/dev/null
fi

if [ ! -x "$T/zig" ]; then
    python3 -m venv "$T/venv"
    "$T/venv/bin/pip" install -q --disable-pip-version-check ziglang==0.17.1
    ln -sf "$("$T/venv/bin/python" -c 'import os, ziglang; print(os.path.dirname(ziglang.__file__))')/zig" "$T/zig"
fi
echo "ready: zig $("$T/zig" version), raylib 5.5"
