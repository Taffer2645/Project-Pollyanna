#!/bin/sh
# Configure and build the port on Linux. Output: build/bin/ProjectPollyanna
# Needs CMake 3.24+, a C compiler, and (Debian/Ubuntu package names) the
# development files SDL3 uses for windows, sound and gamepads:
#   sudo apt install build-essential cmake ninja-build libasound2-dev \
#     libpulse-dev libpipewire-0.3-dev libx11-dev libxext-dev libxcursor-dev \
#     libxi-dev libxrandr-dev libxss-dev libxfixes-dev libxtst-dev \
#     libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev \
#     libegl1-mesa-dev libgl1-mesa-dev libudev-dev libdbus-1-dev
# The built program needs none of them installed to run: SDL loads what
# the system has when it starts.
set -e
root=$(cd "$(dirname "$0")" && pwd)
gen=
command -v ninja >/dev/null 2>&1 && gen="-G Ninja"
[ -f "$root/build/CMakeCache.txt" ] || cmake -S "$root" -B "$root/build" $gen -DCMAKE_BUILD_TYPE=Release
cmake --build "$root/build" --parallel
