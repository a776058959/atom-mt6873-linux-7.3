/* SPDX-License-Identifier: GPL-2.0 */
/* Linux 7.x cfg80211_ops adapters for the vendor 4.14 gen4m driver. */
#ifndef _GL_COMPAT73_H
#define _GL_COMPAT73_H

#include <net/cfg80211.h>

int mtk73_add_key(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
		  u8 key_index, bool pairwise, const u8 *mac_addr,
		  struct key_params *params);
int mtk73_get_key(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
		  u8 key_index, bool pairwise, const u8 *mac_addr, void *cookie,
		  void (*callback)(void *cookie, struct key_params *));
int mtk73_del_key(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
		  u8 key_index, bool pairwise, const u8 *mac_addr);
int mtk73_set_default_key(struct wiphy *wiphy, struct net_device *ndev,
			  int link_id, u8 key_index, bool unicast,
			  bool multicast);
int mtk73_set_default_mgmt_key(struct wiphy *wiphy, struct wireless_dev *wdev,
			       int link_id, u8 key_index);
int mtk73_get_station(struct wiphy *wiphy, struct wireless_dev *wdev,
		      const u8 *mac, struct station_info *sinfo);
int mtk73_change_station(struct wiphy *wiphy, struct wireless_dev *wdev,
			 const u8 *mac, struct station_parameters *params);
int mtk73_add_station(struct wiphy *wiphy, struct wireless_dev *wdev,
		      const u8 *mac, struct station_parameters *params);
int mtk73_del_station(struct wiphy *wiphy, struct wireless_dev *wdev,
		      struct station_del_parameters *params);
int mtk73_tdls_mgmt(struct wiphy *wiphy, struct net_device *ndev,
		    const u8 *peer, int link_id, u8 action_code,
		    u8 dialog_token, u16 status_code, u32 peer_capability,
		    bool initiator, const u8 *buf, size_t len);
int mtk73_remain_on_channel(struct wiphy *wiphy, struct wireless_dev *wdev,
			    struct ieee80211_channel *chan,
			    unsigned int duration, u64 cookie,
			    const u8 *rx_addr);
int mtk73_mgmt_tx(struct wiphy *wiphy, struct wireless_dev *wdev,
		  struct cfg80211_mgmt_tx_params *params, u64 cookie);
void mtk73_update_mgmt_frame_registrations(struct wiphy *wiphy,
					   struct wireless_dev *wdev,
					   struct mgmt_frame_regs *upd);
int mtk73_start_radar_detection(struct wiphy *wiphy, struct net_device *ndev,
				struct cfg80211_chan_def *chandef,
				u32 cac_time_ms, int link_id);
int mtk73_change_beacon(struct wiphy *wiphy, struct net_device *ndev,
			struct cfg80211_ap_update *info);
int mtk73_stop_ap(struct wiphy *wiphy, struct net_device *ndev,
		  unsigned int link_id);
int mtk73_set_wiphy_params(struct wiphy *wiphy, int radio_idx, u32 changed);
int mtk73_set_bitrate_mask(struct wiphy *wiphy, struct net_device *ndev,
			   unsigned int link_id, const u8 *peer,
			   const struct cfg80211_bitrate_mask *mask);
int mtk73_set_tx_power(struct wiphy *wiphy, struct wireless_dev *wdev,
		       int radio_idx, enum nl80211_tx_power_setting type,
		       int mbm);
int mtk73_get_tx_power(struct wiphy *wiphy, struct wireless_dev *wdev,
		       int radio_idx, unsigned int link_id, int *dbm);

#endif /* _GL_COMPAT73_H */
