#!/usr/bin/env bash
# CI only (ci.yml, release.yml): install a pinned ccache and point CMake at it
# through $GITHUB_ENV. The compiler cache itself is restored and saved by
# actions/cache in the workflow (path .ccache, one key per EdgeTX version).
#
# EdgeTX is pinned to release tags, so almost every object compiles the same
# from run to run: a warm cache turns the ~2 min backend build into mostly
# configure, code generation and linking.
#
# The upstream static binary, not apt: apt-get on the runners can stall for
# 10+ minutes (see setup-deps.sh). Pinned by SHA-256 (taken 2026-12-02; the
# release publishes no checksum file, so this pins the first download).
set -euo pipefail
VER=4.11.3
SHA256=7766991b91b3a5a177ab33fa043fe09e72c68586d5a86d20a563a05b74f119c0
URL="https://github.com/ccache/ccache/releases/download/v$VER/ccache-$VER-linux-x86_64.tar.xz"

SUDO=""; [ "$(id -u)" -ne 0 ] && SUDO=sudo
tmp=$(mktemp -d)
curl -fsSL --retry 3 -o "$tmp/ccache.tar.xz" "$URL"
echo "$SHA256  $tmp/ccache.tar.xz" | sha256sum -c -
tar -xf "$tmp/ccache.tar.xz" -C "$tmp"
$SUDO install -m 0755 "$tmp/ccache-$VER-linux-x86_64/ccache" /usr/local/bin/ccache
ccache --version | head -1

: "${GITHUB_ENV:?not running in GitHub Actions}"
{
  echo "CCACHE_DIR=$GITHUB_WORKSPACE/.ccache"
  echo "CCACHE_BASEDIR=$GITHUB_WORKSPACE"
  echo "CCACHE_COMPILERCHECK=content"
  echo "CCACHE_SLOPPINESS=time_macros"
  echo "CCACHE_MAXSIZE=500M"
  echo "CMAKE_C_COMPILER_LAUNCHER=ccache"
  echo "CMAKE_CXX_COMPILER_LAUNCHER=ccache"
} >> "$GITHUB_ENV"
