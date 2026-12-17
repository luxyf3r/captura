#!/usr/bin/env bash
# Unpacks the X11/Cairo -dev headers into .deps/ without sudo, so `make`
# works on a machine that only has the runtime libraries.
set -euo pipefail
cd "$(dirname "$0")/.."

PKGS=(libx11-dev x11proto-dev libcairo2-dev libxrender-dev libxext-dev
      libfontconfig-dev libfreetype-dev libxcb1-dev libxau-dev libxdmcp-dev)
LIBDIR=/usr/lib/x86_64-linux-gnu
[ -d "$LIBDIR" ] || LIBDIR=/usr/lib

mkdir -p .deps/debs .deps/lib
cd .deps/debs
for p in "${PKGS[@]}"; do apt-get download "$p"; done
for d in *.deb; do dpkg-deb -x "$d" ../root; done
cd ../lib
for l in X11 cairo; do
    so=$(ls "$LIBDIR"/lib$l.so.* | sort | head -1)
    ln -sf "$so" "lib$l.so"
done
echo "Listo: ahora corre 'make'."
