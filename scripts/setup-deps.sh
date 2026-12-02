#!/usr/bin/env bash
# Install what EdgeTX's native (simu) build needs on Ubuntu 24.04.
# EdgeTX's code generators use libclang (Python bindings) and Pillow/lz4.
#
# apt runs only for what's missing. GitHub's ubuntu-24.04 runners already
# have g++, cmake, pip and clang-18 (with its libclang and resource headers),
# and apt-get there sometimes stalls 10+ minutes on the Ubuntu mirror (CI
# 2026-12-01). ninja and, if absent, cmake come from PyPI wheels instead.
set -euo pipefail
SUDO=""; [ "$(id -u)" -ne 0 ] && SUDO=sudo

find_libclang() {
  local f
  for f in /usr/lib/llvm-18/lib/libclang.so /usr/lib/llvm-18/lib/libclang.so.1 \
           /usr/lib/x86_64-linux-gnu/libclang-18.so.1; do
    [ -e "$f" ] && { echo "$f"; return 0; }
  done
  return 1
}

apt_pkgs=()
command -v g++ >/dev/null || apt_pkgs+=(g++)
find_libclang >/dev/null || apt_pkgs+=(libclang-18-dev)
python3 -m pip --version >/dev/null 2>&1 || apt_pkgs+=(python3-pip)
if [ ${#apt_pkgs[@]} -gt 0 ]; then
  echo "apt: installing ${apt_pkgs[*]}"
  # fail fast instead of hanging on a stalled mirror
  APT=(timeout 600 apt-get -o Acquire::http::Timeout=30
       -o Acquire::https::Timeout=30 -o Acquire::Retries=3)
  $SUDO "${APT[@]}" update -qq
  $SUDO "${APT[@]}" install -y -qq --no-install-recommends "${apt_pkgs[@]}"
else
  echo "apt: nothing missing, skipped"
fi

# EdgeTX <= 2.10 only searches /usr/lib and /usr/local/lib for libclang.so
$SUDO ln -sf "$(find_libclang)" /usr/local/lib/libclang.so

pip_pkgs=("clang==18.1.8" pillow lz4 jinja2 asciitree pydantic)
command -v ninja >/dev/null || pip_pkgs+=(ninja)
command -v cmake >/dev/null || pip_pkgs+=("cmake>=3.20,<4")
python3 -m pip install --quiet --break-system-packages "${pip_pkgs[@]}"
cmake --version | head -1
ninja --version
