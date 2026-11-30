#!/usr/bin/env bash
set -euo pipefail

VERSION="${ALPINE_VERSION:-3.20.10}"
ARCH="$(uname -m)"
DEST="${1:-rootfs}"
URL="https://dl-cdn.alpinelinux.org/alpine/v3.20/releases/${ARCH}/alpine-minirootfs-${VERSION}-${ARCH}.tar.gz"
TMP="$(mktemp /tmp/minicr-rootfs-XXXXXX.tar.gz)"

mkdir -p "$DEST"
curl -fsSL "$URL" -o "$TMP"
sudo tar -xzf "$TMP" -C "$DEST"
rm -f "$TMP"
echo "rootfs ready: $DEST"
