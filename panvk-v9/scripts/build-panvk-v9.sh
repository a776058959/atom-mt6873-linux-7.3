#!/usr/bin/env bash
# Build the Atom PanVK v9 userspace Vulkan ICD from pinned inputs and package it
# as a versioned driver package plus a rootfs overlay. Runs on Linux arm64
# (GitHub-hosted ubuntu-24.04-arm); never touches the kernel tree or system Mesa.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
V9="$ROOT/panvk-v9"
# shellcheck source=/dev/null
source "$V9/inputs.lock.env"
VERSION="$(tr -d '\r\n' < "$V9/VERSION")"
DIST="${DIST:-$ROOT/dist}"
WORK="${PANVK_BUILD_WORK:-$ROOT/.panvk-v9-work}"
PKG_NAME="atom-panvk-v9-$VERSION"
PKG_DIR="$DIST/$PKG_NAME"
LIB_NAME="libvulkan_panvk_v9.so"
LIB_REL="usr/lib/atom-panvk-v9/$LIB_NAME"
ICD_REL="usr/share/vulkan/icd.d/atom-panvk-v9.json"
DOC_REL="usr/share/doc/atom-panvk-v9"
BUILT_AT="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
BUILT_EPOCH="$(date -u +%s)"
RUN_REPO="${GITHUB_REPOSITORY:-local}"
RUN_ID="${GITHUB_RUN_ID:-local}"
RUN_ATTEMPT="${GITHUB_RUN_ATTEMPT:-1}"
RUN_SHA="${GITHUB_SHA:-local}"
REPO_URL="${GITHUB_SERVER_URL:-https://github.com}/$RUN_REPO"

verify_sha() {
  local file="$1" expected="$2" label="$3" actual
  actual="$(sha256sum "$file" | awk '{print $1}')"
  if [ "$actual" != "$expected" ]; then
    echo "SHA256 mismatch for $label: expected $expected got $actual" >&2
    exit 1
  fi
  echo "SHA256 OK $label $actual"
}

apply_patch() {
  local rel="$1" sha="$2"
  verify_sha "$V9/inputs/$rel" "$sha" "$rel"
  (cd "$SRC" && patch -p1 --batch --forward < "$V9/inputs/$rel")
}

rm -rf "$PKG_DIR" "$DIST/$PKG_NAME-arm64.tar.zst" "$DIST/atom-panvk-v9-overlay-$VERSION.tar.zst"
mkdir -p "$DIST" "$WORK/tarball"
rm -rf "$WORK/src" "$WORK/build"
mkdir -p "$WORK/src"
SRC="$WORK/src"

echo "== fetch pinned Mesa reference $MESA_REPO@$MESA_COMMIT =="
TGZ="$WORK/tarball/mesa-$MESA_COMMIT.tar.gz"
CURL_AUTH=()
if [ -n "${GITHUB_TOKEN:-}" ]; then
  CURL_AUTH=(-H "Authorization: Bearer ${GITHUB_TOKEN}")
fi
curl -fsSL --retry 4 --retry-all-errors --connect-timeout 20 \
  "${CURL_AUTH[@]}" -H "Accept: application/vnd.github+json" \
  "$MESA_TARBALL_URL" -o "$TGZ"
verify_sha "$TGZ" "$MESA_TARBALL_SHA256" "mesa reference tarball"
tar -xzf "$TGZ" -C "$SRC" --strip-components=1

echo "== vendors: pinned Noysz base patch and gpu_queue.c override =="
verify_sha "$V9/inputs/0001-noysz-base-rebase.patch" "$NOYSZ_BASE_PATCH_SHA256" "noysz base patch"
(cd "$SRC" && patch -p1 --batch --forward < "$V9/inputs/0001-noysz-base-rebase.patch")
verify_sha "$V9/inputs/panvk_vX_gpu_queue.c" "$GPU_QUEUE_SHA256" "panvk_vX_gpu_queue.c"
cp "$V9/inputs/panvk_vX_gpu_queue.c" "$SRC/src/panfrost/vulkan/jm/panvk_vX_gpu_queue.c"

echo "== apply v9 DRM fixes and the Atom system-ICD arch9 gate patch =="
apply_patch v9-drm-physical-device.patch "$PATCH_DRM_PHYSICAL_DEVICE_SHA256"
apply_patch v9-drm-tiler-no-mmap.patch "$PATCH_TILER_NO_MMAP_SHA256"
apply_patch v9-system-icd-gate.patch "$PATCH_SYSTEM_ICD_GATE_SHA256"
apply_patch v9-unique-soname.patch "$PATCH_UNIQUE_SONAME_SHA256"
grep -q 'if (arch != 9 && !os_get_option("PAN_I_WANT_A_BROKEN_VULKAN_DRIVER"))' \
  "$SRC/src/panfrost/vulkan/panvk_physical_device.c"
# The Android/kbase gate must remain untouched.
[ "$(grep -c 'PAN_I_WANT_A_BROKEN_VULKAN_DRIVER' "$SRC/src/panfrost/vulkan/panvk_physical_device.c")" -ge 2 ]
echo "arch9 system ICD gate patch verified in source"
grep -q "'vulkan_panvk_v9'," "$SRC/src/panfrost/vulkan/meson.build"
echo "unique PanVK v9 SONAME target patch verified in source"

echo "== configure Mesa (Wayland WSI, panfrost kmd only) =="
cd "$WORK"
meson setup build "$SRC" \
  --wrap-mode=nodownload \
  -Dbuildtype=debugoptimized \
  -Db_ndebug=true \
  -Dvulkan-drivers=panfrost \
  -Dgallium-drivers= \
  -Dplatforms=wayland \
  -Dbuild-tests=false \
  -Dglx=disabled \
  -Dgles2=disabled \
  -Dopengl=false \
  -Degl=disabled \
  -Dgbm=disabled \
  -Dvideo-codecs= \
  -Dpanfrost-kmds=panfrost,panthor \
  2>&1 | tee "$DIST/meson-setup.log"
grep -E 'PANVK|wayland' build/build.ninja | grep -m 20 'VK_USE_PLATFORM_WAYLAND_KHR\|PANVK_USE_WSI_PLATFORM' || true

echo "== build $LIB_NAME =="
set -o pipefail
ninja -C build -j2 -k 0 "src/panfrost/vulkan/$LIB_NAME" 2>&1 | tee "$DIST/build-wayland-wsi.log"
LIB="$WORK/build/src/panfrost/vulkan/$LIB_NAME"
[ -s "$LIB" ]
file "$LIB" | tee "$DIST/library.file.txt"
grep -q 'ARM aarch64' "$DIST/library.file.txt"
grep -a -q 'vkCreateWaylandSurfaceKHR' "$LIB"
grep -a -q 'KHR_surface' "$LIB"
readelf -d "$LIB" | grep -F "Library soname: [$LIB_NAME]" | tee "$DIST/library.soname.txt"
if readelf -d "$LIB" | grep -q 'Library soname: \[libvulkan_panfrost.so\]'; then
  echo "colliding system SONAME remains in candidate: $LIB" >&2
  exit 1
fi

echo "== stage system ICD package =="
mkdir -p "$PKG_DIR/$(dirname "$LIB_REL")" "$PKG_DIR/$(dirname "$ICD_REL")" "$PKG_DIR/$DOC_REL"
install -m 0755 "$LIB" "$PKG_DIR/$LIB_REL"
cat > "$PKG_DIR/$ICD_REL" <<JSON
{
    "file_format_version": "1.0.1",
    "ICD": {
        "api_version": "1.3.0",
        "library_path": "/usr/lib/atom-panvk-v9/$LIB_NAME"
    }
}
JSON
chmod 0644 "$PKG_DIR/$ICD_REL"
if grep -q '\$LIB_NAME' "$PKG_DIR/$ICD_REL"; then
  echo "ICD JSON still contains an unexpanded library name" >&2
  exit 1
fi
grep -q "\"library_path\": \"/usr/lib/atom-panvk-v9/$LIB_NAME\"" "$PKG_DIR/$ICD_REL"

LIB_SHA="$(sha256sum "$PKG_DIR/$LIB_REL" | awk '{print $1}')"
LIB_SIZE="$(stat -c %s "$PKG_DIR/$LIB_REL")"
ICD_SHA="$(sha256sum "$PKG_DIR/$ICD_REL" | awk '{print $1}')"
ICD_SIZE="$(stat -c %s "$PKG_DIR/$ICD_REL")"

cat > "$PKG_DIR/$DOC_REL/manifest.json" <<EOF
{
  "schema": "atom-panvk-v9-package-v1",
  "name": "atom-panvk-v9",
  "version": "$VERSION",
  "architecture": "arm64",
  "built_at": "$BUILT_AT",
  "github": {
    "repository": "$RUN_REPO",
    "commit": "$RUN_SHA",
    "run_id": "$RUN_ID",
    "run_attempt": "$RUN_ATTEMPT",
    "url": "$REPO_URL/actions/runs/$RUN_ID"
  },
  "sources": {
    "mesa_reference": {
      "repo": "$MESA_REPO",
      "commit": "$MESA_COMMIT",
      "tarball_url": "$MESA_TARBALL_URL",
      "tarball_sha256": "$MESA_TARBALL_SHA256"
    },
    "panvk_g99_jm": {
      "repo": "$NOYSZ_REPO",
      "commit": "$NOYSZ_COMMIT",
      "base_patch": "panvk-v9/inputs/0001-noysz-base-rebase.patch",
      "base_patch_sha256": "$NOYSZ_BASE_PATCH_SHA256"
    },
    "gpu_queue_override": {
      "file": "panvk-v9/inputs/panvk_vX_gpu_queue.c",
      "sha256": "$GPU_QUEUE_SHA256"
    }
  },
  "patches": [
    { "file": "v9-drm-physical-device.patch", "sha256": "$PATCH_DRM_PHYSICAL_DEVICE_SHA256" },
    { "file": "v9-drm-tiler-no-mmap.patch", "sha256": "$PATCH_TILER_NO_MMAP_SHA256" },
    { "file": "v9-system-icd-gate.patch", "sha256": "$PATCH_SYSTEM_ICD_GATE_SHA256" },
    { "file": "v9-unique-soname.patch", "sha256": "$PATCH_UNIQUE_SONAME_SHA256" }
  ],
  "build": {
    "meson_version": "1.12.0",
    "buildtype": "debugoptimized",
    "b_ndebug": "true",
    "vulkan_drivers": "panfrost",
    "platforms": "wayland",
    "panfrost_kmds": "panfrost,panthor",
    "wsi": "wayland",
    "soname": "$LIB_NAME"
  },
  "files": {
    "/$LIB_REL": { "size": $LIB_SIZE, "sha256": "$LIB_SHA", "mode": "0755" },
    "/$ICD_REL": { "size": $ICD_SIZE, "sha256": "$ICD_SHA", "mode": "0644" }
  },
  "system_icd": {
    "enabled_by_default": true,
    "env_gate_removed_for_arch": 9,
    "requires_broken_driver_env": false,
    "note": "Unique ICD file name and DT_SONAME; the system Mesa ICD and its libvulkan_panfrost.so remain untouched and are not aliased by this package."
  },
  "acceptance_status": "candidate_pending_device_validation"
}
EOF
cp "$PKG_DIR/$DOC_REL/manifest.json" "$DIST/panvk-v9-manifest.json"
# Checksums are recorded relative to the rootfs/package root so they can be
# verified both from the tar package and after installing the overlay.
(cd "$PKG_DIR" && sha256sum "$LIB_REL" "$ICD_REL" "$DOC_REL/manifest.json" > "$DOC_REL/SHA256SUMS")
cp "$PKG_DIR/$DOC_REL/SHA256SUMS" "$PKG_DIR/SHA256SUMS"

echo "== archive package and rootfs overlay =="
TAR_OPTS=(--sort=name --owner=0 --group=0 --numeric-owner "--mtime=@$BUILT_EPOCH")
rm -f "$WORK/$PKG_NAME.tar" "$WORK/overlay.tar"
tar "${TAR_OPTS[@]}" -C "$DIST" -cf "$WORK/$PKG_NAME.tar" "$PKG_NAME"
zstd -T0 -q -3 -f "$WORK/$PKG_NAME.tar" -o "$DIST/$PKG_NAME-arm64.tar.zst"
tar "${TAR_OPTS[@]}" -C "$PKG_DIR" -cf "$WORK/overlay.tar" usr
zstd -T0 -q -3 -f "$WORK/overlay.tar" -o "$DIST/atom-panvk-v9-overlay-$VERSION.tar.zst"
rm -f "$WORK/$PKG_NAME.tar" "$WORK/overlay.tar"

# Sanity: the archives must be readable zstd tar streams and contain the ICD.
# Consume the full archive listing first: piping tar into grep -q makes tar hit
# SIGPIPE after the first match, which pipefail reports as a tar write error.
zstd -dc "$DIST/$PKG_NAME-arm64.tar.zst" | tar -tf - > "$WORK/package.list"
grep -q 'usr/share/vulkan/icd.d/atom-panvk-v9.json' "$WORK/package.list"
zstd -dc "$DIST/atom-panvk-v9-overlay-$VERSION.tar.zst" | tar -tf - > "$WORK/overlay.list"
grep -q "usr/lib/atom-panvk-v9/$LIB_NAME" "$WORK/overlay.list"
if grep -q 'usr/lib/atom-panvk-v9/libvulkan_panfrost.so' "$WORK/overlay.list"; then
  echo "overlay contains the forbidden colliding system SONAME filename" >&2
  exit 1
fi

(cd "$DIST" && sha256sum "$PKG_NAME-arm64.tar.zst" "atom-panvk-v9-overlay-$VERSION.tar.zst" \
  "panvk-v9-manifest.json" "build-wayland-wsi.log" > SHA256SUMS.txt)

echo "== summary =="
cat "$DIST/SHA256SUMS.txt"
echo "PANVK_PACKAGE_VERSION=$VERSION"
echo "PANVK_LIBRARY_SHA256=$LIB_SHA"
echo "PANVK_LIBRARY_SIZE=$LIB_SIZE"
if [ -n "${GITHUB_OUTPUT:-}" ]; then
  {
    echo "version=$VERSION"
    echo "library-sha256=$LIB_SHA"
    echo "package=atom-panvk-v9-$VERSION-arm64.tar.zst"
    echo "overlay=atom-panvk-v9-overlay-$VERSION.tar.zst"
  } >> "$GITHUB_OUTPUT"
fi
