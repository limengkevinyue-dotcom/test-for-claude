#!/usr/bin/env bash
set -euo pipefail

if [ "${CLAUDE_CODE_REMOTE:-}" != "true" ]; then
  exit 0
fi

apt-get update -qq
apt-get install -y -qq \
  msitools cabextract radare2 \
  mingw-w64 build-essential cmake pkg-config dpkg-deb \
  libgl1-mesa-dev libglew-dev liblua5.1-0-dev libsdl2-dev libtbb-dev libglm-dev \
  python3-pip
pip3 install -q r2pipe capstone

echo "Decompilation and Linux .deb build tools installed."
