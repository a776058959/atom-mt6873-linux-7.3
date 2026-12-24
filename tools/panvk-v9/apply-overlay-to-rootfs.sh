#!/usr/bin/env bash
# Install the PanVK v9 driver overlay into an unpacked Linux rootfs tree.
# Only new files under dedicated paths are written; system Mesa / OpenGL / Vulkan
# files are left untouched. Run as root so ownership and modes are preserved.
#
# Usage: sudo apply-overlay-to-rootfs.sh <rootfs-dir> <atom-panvk-v9-overlay-*.tar.zst>
set -euo pipefail

if [ "$#" -ne 2 ]; then
  echo "usage: sudo $0 <rootfs-dir> <atom-panvk-v9-overlay.tar.zst>" >&2
  exit 2
fi
ROOTFS="$1"
OVERLAY="$2"
[ -d "$ROOTFS" ] || { echo "rootfs dir missing: $ROOTFS" >&2; exit 1; }
[ -f "$OVERLAY" ] || { echo "overlay archive missing: $OVERLAY" >&2; exit 1; }
[ -d "$ROOTFS/usr" ] || { echo "refusing: $ROOTFS does not look like a rootfs (no usr/)" >&2; exit 1; }
if [ "$(id -u)" -ne 0 ]; then
  echo "must run as root (use sudo) to preserve root ownership and modes" >&2
  exit 1
fi
command -v zstd >/dev/null || { echo "zstd is required" >&2; exit 1; }

LIST="$(mktemp)"
BAD="$(mktemp)"
trap 'rm -f "$LIST" "$BAD"' EXIT
zstd -dc "$OVERLAY" | tar -tf - > "$LIST"
[ -s "$LIST" ] || { echo "empty overlay archive" >&2; exit 1; }
if grep -Eq '(^/|(^|/)\.\.(/|$))' "$LIST"; then
  echo "unsafe path in overlay archive" >&2
  exit 1
fi
# Whitelist: the overlay may only create the standard parent directories and
# write the Atom PanVK v9 system ICD layout inside them.
ALLOWED_RE='^(usr/?|usr/lib/?|usr/share/?|usr/share/doc/?|usr/share/vulkan/?|usr/share/vulkan/icd\.d/?|usr/lib/atom-panvk-v9/?|usr/share/doc/atom-panvk-v9/?|usr/lib/atom-panvk-v9/[A-Za-z0-9._-]+|usr/share/vulkan/icd\.d/atom-panvk-v9\.json|usr/share/doc/atom-panvk-v9/[A-Za-z0-9._-]+)$'
grep -Ev "$ALLOWED_RE" "$LIST" > "$BAD" || true
if [ -s "$BAD" ]; then
  echo "overlay contains paths outside the Atom PanVK v9 layout:" >&2
  head -n 20 "$BAD" >&2
  exit 1
fi
# Never overwrite the system Mesa Vulkan ICD or library paths.
if grep -Eq '^usr/lib/(libvulkan_panfrost\.so|libvulkan\.so)|^usr/share/vulkan/icd\.d/(panfrost|intel|radeon|nvidia|virtio|lvp)' "$LIST"; then
  echo "overlay targets a system Mesa path; refusing" >&2
  exit 1
fi
if grep -qx 'usr/lib/atom-panvk-v9/libvulkan_panfrost\.so' "$LIST"; then
  echo "overlay contains the colliding libvulkan_panfrost.so filename; refusing" >&2
  exit 1
fi

echo "== applying PanVK v9 overlay to $ROOTFS =="
# Remove the orphaned library from the rejected 20261224 candidate only.
rm -f "$ROOTFS/usr/lib/atom-panvk-v9/libvulkan_panfrost.so"
zstd -dc "$OVERLAY" | tar --numeric-owner --same-owner -xpf - -C "$ROOTFS"

LIB="$ROOTFS/usr/lib/atom-panvk-v9/libvulkan_panvk_v9.so"
ICD="$ROOTFS/usr/share/vulkan/icd.d/atom-panvk-v9.json"
MAN="$ROOTFS/usr/share/doc/atom-panvk-v9/manifest.json"
SUMS="$ROOTFS/usr/share/doc/atom-panvk-v9/SHA256SUMS"
for f in "$LIB" "$ICD" "$MAN" "$SUMS"; do
  [ -s "$f" ] || { echo "overlay install incomplete, missing: $f" >&2; exit 1; }
done
grep -q '"library_path": "/usr/lib/atom-panvk-v9/libvulkan_panvk_v9.so"' "$ICD"
if readelf -d "$LIB" | grep -q 'Library soname: \[libvulkan_panfrost.so\]'; then
  echo "installed library still carries the colliding system SONAME" >&2
  exit 1
fi
readelf -d "$LIB" | grep -F 'Library soname: [libvulkan_panvk_v9.so]'
(cd "$ROOTFS" && sha256sum -c --quiet usr/share/doc/atom-panvk-v9/SHA256SUMS)
echo "== installed =="
sha256sum "$LIB" "$ICD" "$MAN"
echo "Overlay installed. Default Vulkan now includes /usr/share/vulkan/icd.d/atom-panvk-v9.json"
echo "Rollback: remove /usr/share/vulkan/icd.d/atom-panvk-v9.json (and optionally /usr/lib/atom-panvk-v9)."
