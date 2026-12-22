#!/usr/bin/env bash
# Stage the vendor connectivity tree into Linux for a built-in vmlinux build.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
KERNEL_SRC="${1:-$ROOT/linux}"
OUT="$KERNEL_SRC/drivers/misc/mediatek/connectivity"
VENDOR="$ROOT/wifi/vendor"

rm -rf "$OUT"
mkdir -p "$OUT/wlan/core"

for dir in common wlan/adaptor wlan/core/gen4m include_mt-plat include_btif include_emi; do
	src="$VENDOR/$dir"
	test -d "$src" || { echo "missing vendor directory: $src" >&2; exit 1; }
	mkdir -p "$OUT/$dir"
	cp -a "$src/." "$OUT/$dir/"
done
cp -a "$ROOT/wifi/shim" "$OUT/shim"
cp "$ROOT/wifi/build/intree/connectivity.mk" "$OUT/Makefile"

# Never let host build leftovers from the out-of-tree module builds into vmlinux.
find "$OUT" \( -name '*.o' -o -name '*.ko' -o -name '*.mod' -o -name '*.mod.c' \
	-o -name '*.cmd' -o -name 'Module.symvers' -o -name 'modules.order' \) -type f -delete

misc_make="$KERNEL_SRC/drivers/misc/Makefile"
grep -q 'mediatek/connectivity/' "$misc_make" || \
	printf '\nobj-y += mediatek/connectivity/\n' >> "$misc_make"
echo "staged built-in connectivity into $OUT"
