# Pull in the Atom built-in connectivity configuration (self-contained make).
include $(srctree)/wifi/config-builtin.mk

# SPDX-License-Identifier: GPL-2.0
# Kbuild entry for the MT6875 MediaTek connectivity drivers built into vmlinux.

VENDOR := $(srctree)/drivers/misc/mediatek/connectivity

subdir-ccflags-y += \
	-I$(VENDOR)/include_mt-plat \
	-I$(VENDOR)/include_btif \
	-I$(VENDOR)/include_emi \
	-I$(VENDOR)/common \
	-I$(VENDOR)/common/common_main/include \
	-I$(VENDOR)/common/common_main/linux/include \
	-I$(VENDOR)/common/common_main/linux/pri/include \
	-I$(VENDOR)/common/common_main/platform/include \
	-I$(VENDOR)/common/common_main/core/include \
	-I$(VENDOR)/common/common_detect/drv_init/inc \
	-I$(VENDOR)/common/debug_utility \
	-I$(VENDOR)/wlan/core/gen4m/include \
	-I$(VENDOR)/wlan/core/gen4m/os/linux/include \
	-I$(VENDOR)/wlan/core/gen4m/os/linux/hif/axi/include \
	-I$(VENDOR)/wlan/core/gen4m/os/linux/hif/common/include \
	-I$(VENDOR)/shim/include
subdir-ccflags-y += -include $(VENDOR)/shim/include/wifi_compat.h

obj-y += common/
obj-y += wlan/adaptor/
obj-y += wlan/core/gen4m/
