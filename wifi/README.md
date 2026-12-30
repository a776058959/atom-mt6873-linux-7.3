# MT6875 主线 Linux 7.3.8 内建 Wi‑Fi

Redmi 10X 5G（atom / MT6875，平台代码 mt6873）主线 Wi‑Fi 支持。当前状态：**已实机验收，内建进 vmlinux**，不再使用外部 `.ko`，也不依赖 `uname -r` / vermagic。

当前源码位于完整源码默认分支 `mainline-7.3.8`。该功能最初在旧分支 tag `stage18-wifi-accepted`（CI run `51103337155`）完成实机验收，现随完整源码树维护。

## 源码来源

- Vendor 源码：`mt6873-dev/android_kernel_xiaomi_mt6875`，分支 `SukiSU-Ultra`，commit `ac633ad7548d5af953416e99e3dce8f1842309ec`（Linux 4.14.357 树）。
- 导出子树：`drivers/misc/mediatek/connectivity`；导出包 SHA-256：
  `013c8a505e2d6a4cc8a219931de34aa06677b787fee3598f3cf2b2a095588007`。
- `drivers/misc/mediatek/connectivity/common`、`.../wlan/adaptor`、`.../wlan/core/gen4m` 来自该导出及其后续 7.3 移植改动，完整历史见 git。
- `drivers/misc/mediatek/connectivity/include_mt-plat/mtk_wcn_cmb_stub.h` 来自同 commit 的 `drivers/misc/mediatek/include/mt-plat/`；`.../connectivity/shim` 保存主线 7.3 兼容层。
- 本仓库只包含源码与头文件，不包含固件、NVRAM、校准数据或 `.ko` 二进制；运行时所需固件/NVRAM 由设备上的系统提供。

## 内建方式与配置

- `wifi/config-builtin.mk` 提供内建构建配置，`wifi/config.mk` 定义基础端口参数；
- `.github/workflows/atom-build.yml` 在 Linux 7.3.8 全内核构建中把 WMT 公共层、WLAN adaptor、gen4m 编入 vmlinux，并生成 `builtin-check.txt` 校验内建符号、`builtin mode` 字符串、WEXT guard 与“无 Wi‑Fi `.ko` 需求”；
- 构建配置的 `CONFIG_MTK_COMBO_CHIP` 带 shell 引号，`common/Makefile` 需去掉单引号后再做 `CONSYS_%` filter，否则会漏编 `common_main/platform/mt6873.o`（强 `mtk_wcn_get_consys_ic_ops`）而落入弱实现，触发 `mtk_wmt_probe` 空指针；`builtin-check` 现同时断言该平台对象已编译；
- 实际工作配置沿用 vendor 4.14.357 的 generic CONNAC2X 路径（`CONFIG_MTK_WIFI_CONNAC2X` 不启用，2x2 不启用；依据为原厂工作内核的 `asicPdmaConfig`/`asicCapInit` 与 TX ring `Tok[0/1536]` 证据）；dedicated log、BTIF、测试/服务卸载保持关闭，`MTK_ANDROID_EMI` 走已验证的 EMI 下载路径；
- 内建 `common_drv_init` 将已经由 `wmt_detect` 注册 SDIO 驱动后再次注册返回的 `-EBUSY` 视为预期；未配置的 BT/GPS 可选组件返回 `-1` 不会阻断 WLAN（但会留下两行误标日志，见下）。

## 已实机验收

在完整桌面上使用 `iwd` 实测（最终验证用 recovery SHA-256 `a6ac2f09a6e53418a6300ed2574ba066d080617cec251f3964cdf9911c2fa1c2`，CI `51103337155`，内核 `7.3.8-ge01c0b71519f-dirty`）：

- 内建加载：`common driver init finish:0`、`wlanProbe: probe success`，存在 `wlan0`；不再 `insmod` 外部模块；
- 2.4 GHz 与 5 GHz STA 均可关联；完成 DHCP、网关/DNS/NTP 与 HTTPS 访问（Stage15 实连验收）；
- 已连接状态下直接切换另一 SSID 无需先断开：AIS `NEW_CONNECTION` 请求在 `DISCONNECTING` 期间入队后由修复保留，5 次直接切换实测从 iwd `connect-info` 到 `connected` 约 168–273 ms；
- 手动断开后驱动保持 IDLE（不残留旧连接），随后点击重连约 85–98 ms 恢复；断开后的自动重连也正常；
- 开机首次扫描：`atom-wifi-initial-scan.service` 完成（`Deactivated successfully`），用户确认首次打开列表除已保存网络外还能看到其他 AP；
- `systemd-resolved` 在启动阶段稳定，`invalid ifindex`=0，无重启；整段验收无内核 WARNING/Oops/panic。

关键修复：
- WEXT：丢弃已注销 netdevice 的事件，修复 systemd-resolved 启动时 `invalid ifindex 0` 断言；
- 内建初始化路径对未配置 BT/GPS 的返回与 SDIO 重复注册 `-EBUSY` 做容错，两者不阻断 WLAN；
- gen4m AIS 状态机用 `fgIsNewConnPending` 标记新连接请求，`aisFsmDisconnect` 收尾时保留尚待处理的 RECONNECT，修复已连接态直连切换被 `Remove req=1 → No req anymore` 吞掉的竞态；普通本地断开/漫游重试逻辑不变。

## 已知限制与非阻塞告警

- 只验收并配置了 **单 STA**。AP/热点、P2P/直连、吞吐基准、长时间压测、休眠唤醒均未专项验收。
- 连接状态下 iwd 不周期后台扫描：首次打开网表由一次性初始扫描服务补齐；连接后新出现的 AP 可能在手动刷新后才列出（不影响直连切换已缓存网络）。
- 初始扫描 glue 是发行版侧可选组件：存在 `iwctl` 时调用一次 `scan`，不存在时静默跳过，不影响内核内建 Wi‑Fi。
- `authSendDeauthFrame: No unused DEAUTH_INFO_T !` 是 deauth 发送限速表暂时用满的告警；deauth 仍发出并完成回调，未影响验收中的断开/切换，本次未改动。
- `do_connectivity_driver_init(49/53): do common driver init failed, ret:-1` 来自未启用的 BT/GPS 可选组件，WLAN 随后正常初始化；属于日志误标，非 Wi‑Fi 失败。
- vendor 代码仍带历史编译告警（与移植基线数量一致，改动行无新增告警）；CI 以零错误和 `builtin-check PASS` 为内建验收门。清理这些告警是纯维护项。
- 本次只在指定 Denial 用户态 + iwd 环境实机验收；其他发行版需使用各自的 iwd/PipeWire/systemd 打包与启动方式，内核修复与发行版无关。

更多后续与仓库级待办见 [../docs/STATUS.md](../docs/STATUS.md)。
