/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compile-only stand-in for the vendor RT/MediaTek tcpci_config.h.
 *
 * The real header defines the full struct tcpc_device for the vendor TCPM
 * core, which is not part of this port. The charger_bomb sources treat
 * struct tcpc_device as an opaque handle (they only pass pointers to the
 * tcpm_*() inquiry/DPM helpers), so an opaque definition is sufficient
 * until a vendor-TCPM bridging layer is ever needed.
 */
#ifndef __MEDIATEK_TCPCI_CONFIG_COMPAT_H__
#define __MEDIATEK_TCPCI_CONFIG_COMPAT_H__

struct tcpc_device {
	/* opaque: no member access in the ported charger_bomb sources */
	int _opaque;
};

#endif /* __MEDIATEK_TCPCI_CONFIG_COMPAT_H__ */
