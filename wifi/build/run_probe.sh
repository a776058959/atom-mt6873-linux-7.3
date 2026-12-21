#!/usr/bin/env bash
# Stage15 compile diagnostic harness. It records compiler output for each module
# without claiming that any module is ready for runtime.
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
KERNEL_SRC="${KERNEL_SRC:-$ROOT/linux}"
LOG_DIR="${LOG_DIR:-/tmp/stage15-logs}"
JOBS="${JOBS:-$(nproc)}"
ARCH="${ARCH:-arm64}"
CROSS_COMPILE="${CROSS_COMPILE:-aarch64-linux-gnu-}"
VENDOR="$ROOT/wifi/vendor"

set -a
. "$ROOT/wifi/config.mk"
set +a

mkdir -p "$LOG_DIR"
echo "root=$ROOT kernel=$KERNEL_SRC jobs=$JOBS" > "$LOG_DIR/run-info.txt"
make -C "$KERNEL_SRC" --no-print-directory kernelrelease >> "$LOG_DIR/run-info.txt" 2>&1 || true
grep -E '^CONFIG_(CFG80211|CFG80211_WEXT|WIRELESS_EXT|WEXT|RFKILL|MODULES|NET)=' \
	"$KERNEL_SRC/.config" > "$LOG_DIR/kernel-wifi-config.txt" 2>&1 || true

COMMON_INCLUDES=""
for dir in \
	"$VENDOR/include_mt-plat" \
	"$VENDOR/include_btif" \
	"$VENDOR/include_emi" \
	"$VENDOR/common" \
	"$VENDOR/common/common_main/include" \
	"$VENDOR/common/common_main/linux/include" \
	"$VENDOR/common/common_main/linux/pri/include" \
	"$VENDOR/common/common_main/platform/include" \
	"$VENDOR/common/common_main/core/include" \
	"$VENDOR/common/common_detect/drv_init/inc" \
	"$VENDOR/common/debug_utility" \
	"$VENDOR/wlan/core/gen4m/include" \
	"$VENDOR/wlan/core/gen4m/os/linux/include" \
	"$VENDOR/wlan/core/gen4m/os/linux/hif/axi/include" \
	"$VENDOR/wlan/core/gen4m/os/linux/hif/common/include" \
	"$ROOT/wifi/shim/include"; do
	COMMON_INCLUDES="$COMMON_INCLUDES -I$dir"
done
PROBE_KCFLAGS="$COMMON_INCLUDES -include $ROOT/wifi/shim/include/wifi_compat.h -Wno-error"

run_one() {
	name="$1"
	shift
	echo "=== $name"
	rm -f "$LOG_DIR/$name.rc"
	set +e
	"$@" > "$LOG_DIR/$name.log" 2>&1
	rc=$?
	set -e
	echo "$rc" > "$LOG_DIR/$name.rc"
	lines=$(wc -l < "$LOG_DIR/$name.log" | tr -d ' ')
	errs=$(grep -E -c 'fatal error:|error:' "$LOG_DIR/$name.log" || true)
	echo "$name: rc=$rc log=$LOG_DIR/$name.log lines=$lines error_lines=$errs"
	if [ "$rc" -ne 0 ]; then
		grep -E -m 8 'fatal error:|error:' "$LOG_DIR/$name.log" || true
	fi
}

set +e

# Reset the kernel-side base symbol table before each external modpost. The
# vmlinux-only build emits vmlinux.symvers (7.3 layout).
reset_kernel_symvers() {
	cp "$KERNEL_SRC/vmlinux.symvers" "$KERNEL_SRC/Module.symvers"
}

# 1. WMT platform/core first: its exports are required by the adaptor and gen4m.
reset_kernel_symvers
run_one wmt_drv make -C "$KERNEL_SRC" -j"$JOBS" ARCH="$ARCH" \
	CROSS_COMPILE="$CROSS_COMPILE" M="$VENDOR/common" \
	CONFIG_MTK_COMBO=y CONFIG_MTK_COMBO_CHIP='"CONSYS_6873"' \
	CONNSYS_PLATFORM=mt6873 CONFIG_WLAN_DRV_BUILD_IN=n \
	CONFIG_MTK_CONN_LTE_IDC_SUPPORT=n CONFIG_MTK_BTIF=n \
	CONFIG_MTK_DEVAPC=n MTK_CONSYS_ADIE=mt6635 \
	WMT_LEGACY_UART=$(WMT_LEGACY_UART) \
	TARGET_BUILD_VARIANT=user KCFLAGS="$PROBE_KCFLAGS" \
	KBUILD_CFLAGS_MODULE="-DMODULE -Wno-error" \
	KBUILD_MODPOST_WARN=1 \
	V=1 -k modules
	echo "--- wmt build products"
	ls -la "$VENDOR/common" | grep -E 'wmt_drv|modules\.order|Module\.symvers' || true
	echo "--- wmt modules.order"
	cat "$VENDOR/common/modules.order" 2>/dev/null || true

# 2. Userspace-facing Wi-Fi control module; link against the WMT exports.
reset_kernel_symvers
run_one adaptor make -C "$KERNEL_SRC" -j"$JOBS" ARCH="$ARCH" \
	CROSS_COMPILE="$CROSS_COMPILE" M="$VENDOR/wlan/adaptor" \
	ADAPTOR_OPTS=CONNAC2X2 CONFIG_WLAN_DRV_BUILD_IN=n \
	CONFIG_MTK_CONN_LTE_IDC_SUPPORT=n KCFLAGS="$PROBE_KCFLAGS" \
	KBUILD_CFLAGS_MODULE="-DMODULE -Wno-error" \
	KBUILD_EXTRA_SYMBOLS="$VENDOR/common/Module.symvers" \
	KBUILD_MODPOST_WARN=1 \
	V=0 -k modules

# 3. Full gen4m. The first round is diagnostic only; many legacy API and vendor
#    header errors are expected before any meaningful linking is possible.
reset_kernel_symvers
run_one gen4m make -C "$KERNEL_SRC" -j"$JOBS" ARCH="$ARCH" \
	CROSS_COMPILE="$CROSS_COMPILE" M="$VENDOR/wlan/core/gen4m" \
	MODULE_NAME=wlan_drv_gen4m CONFIG_MTK_SUPPORT_OS=linux \
	CONFIG_MTK_COMBO_WIFI=m CONFIG_WLAN_DRV_BUILD_IN=n \
	MTK_PLATFORM=mt6873 CONFIG_MTK_PLATFORM='"mt6873"' \
	MTK_COMBO_CHIP=CONNAC2X2 WLAN_CHIP_ID=6873 \
	CONFIG_MTK_COMBO_WIFI_HIF=axi MTK_ANDROID_WMT=y MTK_ANDROID_EMI=n \
	WIFI_IP_SET=3 WIFI_ENABLE_GCOV=n MTK_WLAN_SERVICE=no \
	TARGET_BUILD_VARIANT=user KCFLAGS="$PROBE_KCFLAGS" \
	KBUILD_CFLAGS_MODULE="-DMODULE -Wno-error" \
	KBUILD_EXTRA_SYMBOLS="$VENDOR/common/Module.symvers $VENDOR/wlan/adaptor/Module.symvers" \
	KBUILD_MODPOST_WARN=1 \
	V=0 -k modules

set -e

{
	for name in adaptor wmt_drv gen4m; do
		rc=$(cat "$LOG_DIR/$name.rc" 2>/dev/null || echo missing)
		lines=$(wc -l < "$LOG_DIR/$name.log" 2>/dev/null | tr -d ' ')
		echo "$name rc=$rc lines=${lines:-0}"
	done
	echo "--- top diagnostics"
	grep -hE 'fatal error:|error:' "$LOG_DIR"/adaptor.log "$LOG_DIR"/wmt_drv.log "$LOG_DIR"/gen4m.log 2>/dev/null \
		| sed -E 's#^.*/wifi/vendor/#wifi/vendor/#' | sort | uniq -c | sort -nr | head -80 || true
	echo "--- generated modules and symbol tables"
	find "$VENDOR" \( -name '*.ko' -o -name 'Module.symvers' \) -type f -printf '%p %s bytes\n' 2>/dev/null || true
	echo "--- unresolved modpost symbols"
	grep -h '^WARNING: modpost:.*undefined!' "$LOG_DIR"/*.log 2>/dev/null | sort -u | head -120 || true
} > "$LOG_DIR/summary.txt"

for entry in \
	"wmt_drv:$VENDOR/common/wmt_drv.ko:$VENDOR/common/wmt_drv.o" \
	"adaptor:$VENDOR/wlan/adaptor/wmt_chrdev_wifi.ko:$VENDOR/wlan/adaptor/wmt_chrdev_wifi.o" \
	"gen4m:$VENDOR/wlan/core/gen4m/wlan_drv_gen4m.ko:$VENDOR/wlan/core/gen4m/wlan_drv_gen4m.o"; do
	name=${entry%%:*}
	rest=${entry#*:}
	ko=${rest%%:*}
	obj=${rest#*:}
	target="$ko"
	[ -s "$target" ] || target="$obj"
	if [ -s "$target" ]; then
		"${CROSS_COMPILE}nm" -u "$target" | awk '{print $NF}' | sort -u > "$LOG_DIR/$name.undef.txt"
		echo "$name: $(wc -l < "$LOG_DIR/$name.undef.txt") undefined symbols"
	fi
done

cat "$LOG_DIR/summary.txt"

fail=0
for name in adaptor wmt_drv gen4m; do
	[ "$(cat "$LOG_DIR/$name.rc" 2>/dev/null || echo missing)" = "0" ] || fail=1
done
exit "$fail"
