// SPDX-License-Identifier: GPL-2.0
/*
 * Linux 7.x cfg80211_ops entry points for the MediaTek gen4m driver.
 * These wrappers adapt only the callback ABI; the vendor implementation
 * remains in gl_cfg80211.c/gl_p2p_cfg80211.c.
 */
#include "precomp.h"
#include "gl_compat73.h"

int mtk73_add_key(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
		  u8 key_index, bool pairwise, const u8 *mac_addr,
		  struct key_params *params)
{
	return mtk_cfg_add_key(wiphy, wdev->netdev, key_index, pairwise,
			       mac_addr, params);
}

int mtk73_get_key(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
		  u8 key_index, bool pairwise, const u8 *mac_addr, void *cookie,
		  void (*callback)(void *cookie, struct key_params *))
{
	return mtk_cfg_get_key(wiphy, wdev->netdev, key_index, pairwise,
			       mac_addr, cookie, callback);
}

int mtk73_del_key(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
		  u8 key_index, bool pairwise, const u8 *mac_addr)
{
	return mtk_cfg_del_key(wiphy, wdev->netdev, key_index, pairwise,
			       mac_addr);
}

int mtk73_set_default_key(struct wiphy *wiphy, struct net_device *ndev,
			  int link_id, u8 key_index, bool unicast,
			  bool multicast)
{
	return mtk_cfg_set_default_key(wiphy, ndev, key_index, unicast,
				       multicast);
}

int mtk73_set_default_mgmt_key(struct wiphy *wiphy, struct wireless_dev *wdev,
			       int link_id, u8 key_index)
{
	return mtk_cfg_set_default_mgmt_key(wiphy, wdev->netdev, key_index);
}

int mtk73_get_station(struct wiphy *wiphy, struct wireless_dev *wdev,
		      const u8 *mac, struct station_info *sinfo)
{
	return mtk_cfg_get_station(wiphy, wdev->netdev, mac, sinfo);
}

int mtk73_change_station(struct wiphy *wiphy, struct wireless_dev *wdev,
			 const u8 *mac, struct station_parameters *params)
{
	return mtk_cfg_change_station(wiphy, wdev->netdev, mac, params);
}

int mtk73_add_station(struct wiphy *wiphy, struct wireless_dev *wdev,
		      const u8 *mac, struct station_parameters *params)
{
	return mtk_cfg_add_station(wiphy, wdev->netdev, mac, params);
}

int mtk73_del_station(struct wiphy *wiphy, struct wireless_dev *wdev,
		      struct station_del_parameters *params)
{
	return mtk_cfg_del_station(wiphy, wdev->netdev, params);
}

int mtk73_tdls_mgmt(struct wiphy *wiphy, struct net_device *ndev,
		    const u8 *peer, int link_id, u8 action_code,
		    u8 dialog_token, u16 status_code, u32 peer_capability,
		    bool initiator, const u8 *buf, size_t len)
{
	return mtk_cfg_tdls_mgmt(wiphy, ndev, peer, action_code, dialog_token,
				 status_code, peer_capability, initiator, buf, len);
}

int mtk73_remain_on_channel(struct wiphy *wiphy, struct wireless_dev *wdev,
			    struct ieee80211_channel *chan,
			    unsigned int duration, u64 cookie,
			    const u8 *rx_addr)
{
	u64 compat_cookie = cookie;

	/* ABI bridge: cfg80211 7.3 supplies the cookie. The legacy path returns
	 * a driver cookie through the pointer; refine its allocation in the
	 * runtime cleanup once ROC exchange is exercised. */
	return mtk_cfg_remain_on_channel(wiphy, wdev, chan, duration,
					 &compat_cookie);
}

int mtk73_mgmt_tx(struct wiphy *wiphy, struct wireless_dev *wdev,
		  struct cfg80211_mgmt_tx_params *params, u64 cookie)
{
	u64 compat_cookie = cookie;

	return mtk_cfg_mgmt_tx(wiphy, wdev, params, &compat_cookie);
}

void mtk73_update_mgmt_frame_registrations(struct wiphy *wiphy,
					   struct wireless_dev *wdev,
					   struct mgmt_frame_regs *upd)
{
	const u16 types[] = { MAC_FRAME_PROBE_REQ, MAC_FRAME_ACTION };
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(types); i++) {
		bool reg = upd->interface_stypes & BIT(types[i] >> 4);

		mtk_cfg_mgmt_frame_register(wiphy, wdev, types[i], reg);
	}
}

int mtk73_start_radar_detection(struct wiphy *wiphy, struct net_device *ndev,
				struct cfg80211_chan_def *chandef,
				u32 cac_time_ms, int link_id)
{
	return mtk_cfg_start_radar_detection(wiphy, ndev, chandef, cac_time_ms);
}

int mtk73_change_beacon(struct wiphy *wiphy, struct net_device *ndev,
			struct cfg80211_ap_update *info)
{
	return mtk_cfg_change_beacon(wiphy, ndev, &info->beacon);
}

int mtk73_stop_ap(struct wiphy *wiphy, struct net_device *ndev,
		  unsigned int link_id)
{
	return mtk_cfg_stop_ap(wiphy, ndev);
}

int mtk73_set_wiphy_params(struct wiphy *wiphy, int radio_idx, u32 changed)
{
	return mtk_cfg_set_wiphy_params(wiphy, changed);
}

int mtk73_set_bitrate_mask(struct wiphy *wiphy, struct net_device *ndev,
			   unsigned int link_id, const u8 *peer,
			   const struct cfg80211_bitrate_mask *mask)
{
	return mtk_cfg_set_bitrate_mask(wiphy, ndev, peer, mask);
}

int mtk73_set_tx_power(struct wiphy *wiphy, struct wireless_dev *wdev,
		       int radio_idx, enum nl80211_tx_power_setting type,
		       int mbm)
{
	return mtk_cfg_set_txpower(wiphy, wdev, type, mbm);
}

int mtk73_get_tx_power(struct wiphy *wiphy, struct wireless_dev *wdev,
		       int radio_idx, unsigned int link_id, int *dbm)
{
	return mtk_cfg_get_txpower(wiphy, wdev, dbm);
}
