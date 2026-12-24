#!/usr/bin/env bash
# Inject the PanVK v9 overlay into a raw ext4 rootfs image without modifying the
# base image in place. Linux host with root privileges + loop mount required.
#
# Usage:
#   sudo inject-overlay-into-image.sh <base-rootfs.img[.zst]> <overlay.tar.zst> <out-rootfs.img>
set -euo pipefail

if [ "$#" -ne 3 ]; then
  echo "usage: sudo $0 <base-rootfs.img|base-rootfs.img.zst> <overlay.tar.zst> <out-rootfs.img>" >&2
  exit 2
fi
BASE="$1"
OVERLAY="$2"
OUT="$3"
[ -f "$BASE" ] || { echo "base rootfs missing: $BASE" >&2; exit 1; }
[ -f "$OVERLAY" ] || { echo "overlay missing: $OVERLAY" >&2; exit 1; }
if [ "$(id -u)" -ne 0 ]; then
  echo "must run as root (use sudo) on a Linux host with loop devices" >&2
  exit 1
fi
for tool in zstd mount umount e2fsck sha256sum; do
  command -v "$tool" >/dev/null || { echo "missing required tool: $tool" >&2; exit 1; }
done
if [ -e "$OUT" ] && [ "$(realpath -m "$BASE")" = "$(realpath -m "$OUT")" ]; then
  echo "refusing: output path equals base image" >&2
  exit 1
fi
OUT_DIR="$(dirname "$OUT")"
mkdir -p "$OUT_DIR"
rm -f "$OUT"
TMP_OUT="$OUT.partial"
rm -f "$TMP_OUT"
cleanup() {
  if mountpoint -q "$MNT" 2>/dev/null; then umount "$MNT" || true; fi
  rmdir "$MNT" 2>/dev/null || true
  rm -f "$TMP_OUT"
}
MNT="$(mktemp -d)"
trap cleanup EXIT

echo "== materialising a writable copy of the base rootfs =="
if [ "${BASE%.zst}" != "$BASE" ]; then
  zstd -dc "$BASE" > "$TMP_OUT"
else
  cp --reflink=auto --sparse=always "$BASE" "$TMP_OUT"
fi
# ext4 superblock magic 0xef53 lives at byte offset 1080 (little endian: 53 ef).
MAGIC="$(od -An -tx1 -j1080 -N2 "$TMP_OUT" | tr -d ' \n')"
[ "$MAGIC" = "53ef" ] || { echo "base image is not ext4 (magic=$MAGIC)" >&2; exit 1; }

mount -o loop,rw "$TMP_OUT" "$MNT"
"$(dirname "${BASH_SOURCE[0]}")/apply-overlay-to-rootfs.sh" "$MNT" "$OVERLAY"
sync
umount "$MNT"
e2fsck -fn "$TMP_OUT"
mv "$TMP_OUT" "$OUT"
echo "== output image =="
ls -l "$OUT"
sha256sum "$OUT"
