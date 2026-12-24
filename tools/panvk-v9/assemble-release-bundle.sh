#!/usr/bin/env bash
# Combine the kernel compile artifact and the PanVK v9 userspace driver package
# into one versioned release directory. Runs on a normal ubuntu-latest runner;
# needs only bash, coreutils and python3.
#
# Usage: assemble-release-bundle.sh <kernel-artifact-dir> <panvk-artifact-dir> <out-dir>
set -euo pipefail

if [ "$#" -ne 3 ]; then
  echo "usage: $0 <kernel-artifact-dir> <panvk-artifact-dir> <out-dir>" >&2
  exit 2
fi
KERNEL_DIR="$1"
PANVK_DIR="$2"
OUT="$3"
[ -d "$KERNEL_DIR" ] || { echo "missing kernel artifact dir: $KERNEL_DIR" >&2; exit 1; }
[ -d "$PANVK_DIR" ] || { echo "missing PanVK artifact dir: $PANVK_DIR" >&2; exit 1; }

find_one() {
  local dir="$1" pattern="$2" label="$3" found
  found="$(find "$dir" -type f -name "$pattern" | sort | head -n 1)"
  if [ -z "$found" ]; then
    echo "missing required file ($label): $pattern under $dir" >&2
    exit 1
  fi
  printf '%s\n' "$found"
}

IMAGE="$(find_one "$KERNEL_DIR" 'Image.gz' 'kernel Image.gz')"
DTB="$(find_one "$KERNEL_DIR" 'mt6875-atom-usb.dtb' 'kernel DTB')"
PACKAGE="$(find_one "$PANVK_DIR" 'atom-panvk-v9-*-arm64.tar.zst' 'PanVK driver package')"
OVERLAY="$(find_one "$PANVK_DIR" 'atom-panvk-v9-overlay-*.tar.zst' 'PanVK rootfs overlay')"
PMANIFEST="$(find_one "$PANVK_DIR" 'panvk-v9-manifest.json' 'PanVK manifest')"

rm -rf "$OUT"
mkdir -p "$OUT/kernel" "$OUT/panvk"
cp "$IMAGE" "$OUT/kernel/Image.gz"
cp "$DTB" "$OUT/kernel/mt6875-atom-usb.dtb"
for logname in stage15-image.log stage15-vmlinux.log builtin-check.txt; do
  src="$(find "$KERNEL_DIR" -type f -name "$logname" | sort | head -n 1 || true)"
  if [ -n "$src" ]; then cp "$src" "$OUT/kernel/$logname"; fi
done
cp "$PACKAGE" "$OUT/panvk/"
cp "$OVERLAY" "$OUT/panvk/"
cp "$PMANIFEST" "$OUT/panvk/panvk-v9-manifest.json"
for logname in build-wayland-wsi.log library.file.txt meson-setup.log SHA256SUMS.txt; do
  src="$(find "$PANVK_DIR" -type f -name "$logname" | sort | head -n 1 || true)"
  if [ -n "$src" ]; then cp "$src" "$OUT/panvk/$logname"; fi
done

PKG_VERSION="$(python3 -c 'import json,sys; m=json.load(open(sys.argv[1],encoding="utf-8")); print(m["version"])' "$PMANIFEST")"
PKG_LIB_SHA="$(python3 -c 'import json,sys; m=json.load(open(sys.argv[1],encoding="utf-8")); print(next(v["sha256"] for k,v in m["files"].items() if k.endswith("libvulkan_panfrost.so")))' "$PMANIFEST")"
PKG_LIB_SIZE="$(python3 -c 'import json,sys; m=json.load(open(sys.argv[1],encoding="utf-8")); print(next(v["size"] for k,v in m["files"].items() if k.endswith("libvulkan_panfrost.so")))' "$PMANIFEST")"

sha256_of() { sha256sum "$1" | awk '{print $1}'; }
size_of() { stat -c %s "$1"; }
IMAGE_SHA="$(sha256_of "$OUT/kernel/Image.gz")"
IMAGE_SIZE="$(size_of "$OUT/kernel/Image.gz")"
DTB_SHA="$(sha256_of "$OUT/kernel/mt6875-atom-usb.dtb")"
DTB_SIZE="$(size_of "$OUT/kernel/mt6875-atom-usb.dtb")"
PACKAGE_SHA="$(sha256_of "$OUT/panvk/$(basename "$PACKAGE")")"
PACKAGE_SIZE="$(size_of "$OUT/panvk/$(basename "$PACKAGE")")"
OVERLAY_SHA="$(sha256_of "$OUT/panvk/$(basename "$OVERLAY")")"
OVERLAY_SIZE="$(size_of "$OUT/panvk/$(basename "$OVERLAY")")"
ASSEMBLED_AT="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
RUN_REPO="${GITHUB_REPOSITORY:-local}"
RUN_ID="${GITHUB_RUN_ID:-local}"
RUN_ATTEMPT="${GITHUB_RUN_ATTEMPT:-1}"
RUN_SHA="${GITHUB_SHA:-local}"

cat > "$OUT/RELEASE-MANIFEST.json" <<EOF
{
  "schema": "atom-release-bundle-v1",
  "assembled_at": "$ASSEMBLED_AT",
  "github": {
    "repository": "$RUN_REPO",
    "commit": "$RUN_SHA",
    "run_id": "$RUN_ID",
    "run_attempt": "$RUN_ATTEMPT"
  },
  "kernel": {
    "kernel_release": "7.3.8 atom MT6875 mainline candidate",
    "artifact_name": "stage15-wifi-probe-$RUN_ID-$RUN_ATTEMPT",
    "image_gz": { "file": "kernel/Image.gz", "size": $IMAGE_SIZE, "sha256": "$IMAGE_SHA" },
    "dtb": { "file": "kernel/mt6875-atom-usb.dtb", "size": $DTB_SIZE, "sha256": "$DTB_SHA" }
  },
  "panvk_v9": {
    "version": "$PKG_VERSION",
    "architecture": "arm64",
    "package": "panvk/$(basename "$PACKAGE")",
    "package_size": $PACKAGE_SIZE,
    "package_sha256": "$PACKAGE_SHA",
    "overlay": "panvk/$(basename "$OVERLAY")",
    "overlay_size": $OVERLAY_SIZE,
    "overlay_sha256": "$OVERLAY_SHA",
    "library_sha256": "$PKG_LIB_SHA",
    "library_size": $PKG_LIB_SIZE,
    "manifest": "panvk/panvk-v9-manifest.json",
    "install_layout": {
      "library": "/usr/lib/atom-panvk-v9/libvulkan_panfrost.so",
      "icd": "/usr/share/vulkan/icd.d/atom-panvk-v9.json"
    }
  },
  "recovery_image": null,
  "recovery_note": "CI bundle carries the recovery-ready kernel Image.gz and DTB. The 128 MiB AVB recovery template stays outside git; repack locally with the verified template and tools/panvk-v9/pack-recovery-avb.js.",
  "acceptance_status": "candidate_pending_device_validation",
  "validation_required": [
    "clean-env vulkaninfo --summary shows Mali-G57 MC5 / DRIVER_ID_MESA_PANVK",
    "vk_v9_smoke: SMOKE_ALL_PASS",
    "vkcube --wsi wayland 30 s visible window WSI_RC=124",
    "vkcube --wsi wayland 180 s SOAK_RC=124, error-keyword delta 0",
    "system OpenGL/Denial desktop unaffected"
  ]
}
EOF

(cd "$OUT" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
echo "== release bundle =="
(cd "$OUT" && find . -maxdepth 2 -type f | sort)
echo "--- SHA256SUMS ---"
cat "$OUT/SHA256SUMS"
if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
  {
    echo "### Atom release bundle"
    echo "- PanVK v9 version: \`$PKG_VERSION\`"
    echo "- libvulkan_panfrost.so SHA-256: \`$PKG_LIB_SHA\`"
    echo "- kernel Image.gz SHA-256: \`$IMAGE_SHA\`"
    echo "- DTB SHA-256: \`$DTB_SHA\`"
    echo "- recovery_image: not assembled in CI (AVB template external)"
  } >> "$GITHUB_STEP_SUMMARY"
fi
