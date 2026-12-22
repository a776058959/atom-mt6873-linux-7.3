# Stage15 MT6875 Wi‑Fi out-of-tree port

This directory is the isolated porting workspace for the built-in Wi‑Fi stack of
Redmi 10X 5G (MT6875 / platform code mt6873) on mainline Linux 7.3.8.

## Provenance

- Vendor source: `mt6873-dev/android_kernel_xiaomi_mt6875`, branch `SukiSU-Ultra`,
  commit `ac633ad7548d5af953416e99e3dce8f1842309ec` (Linux 4.14.357 tree).
- Exported subtree: `drivers/misc/mediatek/connectivity`.
- Export tarball SHA-256:
  `013c8a505e2d6a4cc8a219931de34aa06677b787fee3598f3cf2b2a095588007`.
- `wifi/vendor/common`, `wifi/vendor/wlan/adaptor` and
  `wifi/vendor/wlan/core/gen4m` are imported from that export; the initial
  snapshot is in commit `cf2e1ab`, and later port-only changes are visible in
  the branch history.
  `wifi/vendor/include_mt-plat/mtk_wcn_cmb_stub.h` is the real vendor header
  from `drivers/misc/mediatek/include/mt-plat/` in the same commit, needed by
  the WMT public headers.
- No firmware, NVRAM, calibration data or `.ko` binaries belong in this tree.

## Build probe

`.github/workflows/stage15-wifi.yml` prepares a mainline 7.3.8 tree with the
existing Stage13 patches, enables CFG80211, and invokes
`wifi/build/run_probe.sh`. A red probe run means compiler diagnostics were
collected, not that the port is complete.

`wifi/config.mk` is both shell-sourceable and valid make syntax for simple
variables. It fixes the initial compile-probe configuration:

- platform `mt6873`, `MTK_COMBO_CHIP=CONNAC2X2`, AXIS HIF, `WIFI_IP_SET=3`;
- `CONFIG_MTK_WIFI_CONNAC2X` / `_2x2` are intentionally **not** enabled:
  the working vendor 4.14.357 kernel exposes generic `asicPdmaConfig` /
  `asicCapInit` and no `asicConnac2x*` symbols, and its HIF stats show
  `Tok[0/1536]` (TX ring 512, non-2x2). This supersedes the earlier inventory
  assumption that `CONFIG_MTK_WIFI_CONNAC2X=y` was required;
- dedicated log, BTIF and test/service offload remain off. `MTK_ANDROID_EMI=y`
  enables the existing `wlanDownloadEMISection()` path so regions carrying
  feature bit 7 are written into the 4 MiB EMI window. This is independent of
  the generic `CONFIG_MTK_WIFI_CONNAC2X=n` path; the EMI MPU hook remains a
  linkable no-op until a native isolation driver replaces it.

Only compile/modpost results come from CI. Passing compilation is not probe or
Wi‑Fi validation; no device flashing is part of Stage15's bring-up gate.
