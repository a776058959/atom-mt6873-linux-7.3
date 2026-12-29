# Atom MT6875 / Linux 7.3.8 项目状态

状态日期：2026-12-30

本文件描述 `mainline-7.3.8` 完整源码分支的当前状态。源码与 CI 通过只代表可构建；硬件功能结论来自各阶段实机验收。更早的阶段文档只作追溯，不作为当前能力声明。

## 1. 分支形态与基线

- 设备：Redmi 10X 5G（`atom` / `M2004J7AC`），天玑 820 / **MT6875**，软件平台标识 `mt6873`。
- 默认分支：`mainline-7.3.8`；仓库根即 Linux **7.3.8** 完整源码树。
- 来源 tarball：`linux-7.3.8.tar.xz`，SHA-256 `92e118f37ec9971bb20f91144cc5907fac4af7899f60109681ce2462e0e22eec`。
- 原 `stage42-graded-boost` 分支的 102 个移植补丁已按原顺序逐个换算为 `mainline-7.3.8` 的普通 Git 提交，并补上 MT6875 设备树与内建 Wi‑Fi 的集成提交。
- 旧的 `main`、`stage*`、`archive/*` 分支与四个验收 tag（`stage18-wifi-accepted`、`stage19-gpu-accepted`、`stage20-gpu-runtime-pm-accepted`、`stage21b-gpu-dvfs-accepted`）原样保留；没有删除或改写。
- 旧 `patches/`、`dts/`、staging 的 `wifi/vendor`、`wifi/shim`、`wifi/build/intree` 不放入新树；内容已进入普通源码树与 Git 历史。
- 旧分支的早期分析文档保存在 `docs/legacy/PATCH-STATUS.md` 与 `docs/legacy/CONFLICT-ANALYSIS.md`，只作历史快照。

## 2. 构建、配置与 CI

### 生产配置

- 单一真源：`arch/arm64/configs/atom_defconfig`。
- 它由上游 `arch/arm64/configs/defconfig` 合并参考片段 `configs/atom-ufs-drivers.config`、`configs/atom-wifi-iwd-crypto.config`，并显式开启 `MODULES/NET/WIRELESS/CFG80211/CFG80211_WEXT/WIRELESS_EXT/WEXT_CORE/WEXT_PROC/WEXT_SPY/RFKILL`、`CONFIG_WERROR=n` 形成。
- `configs/atom-iommu-dma-debug.config` 是诊断配置（`DMA_API_DEBUG`、`IOMMU_DEBUGFS`、`PM_SLEEP_DEBUG`、`DPM_WATCHDOG`），仅按需使用，**不并入生产配置**。
- 关键配置必须为 `y`：UFS host/MediaTek/PHY、PSTORE 系列、pinctrl/PMIC/MT6315、MTK_SCPSYS/CCF/CMDQ/MMSYS/SMI/IOMMU、I2C/SPI/USB/DRM/Panfrost、触控 `TOUCHSCREEN_EDT_FT5X06`、Wi‑Fi 内建及 iwd 所需内建加密用户 API、kexec/crash dump、PMIC 诊断等。
- `CONFIG_CRASH_RESERVE` 是隐藏布尔符号，由 `CONFIG_CRASH_DUMP=y` 选中；源码配置检查 `CRASH_DUMP=y`，CI 在 `make atom_defconfig` 解析后同时断言 `.config` 中的 `CRASH_RESERVE=y`。

### CI

主工作流 `.github/workflows/atom-build.yml`：

- 触发：`push` 到 `mainline-7.3.8`、指向该分支的 PR、`workflow_dispatch`。
- 依赖：`gcc-aarch64-linux-gnu`、`bc`、`bison`、`flex`、`libssl-dev`、`libelf-dev`、`device-tree-compiler`、`ccache`。
- ccache：缓存目录 `.ccache`，`CCACHE_MAXSIZE=500M`，`CCACHE_COMPILERCHECK=content`；先恢复（当前 ref 前缀 → 全局前缀），成功构建后保存该次提交的精确 key。缓存只是加速，不替代构建与检查。
- 配置检查：保留原 Stage15 的内建加密符号断言，同时检查 kexec/crash dump、PMIC 诊断等符号。
- 构建目标：`Image.gz`、`mediatek/mt6875-atom-usb.dtb`、`vmlinux`；同时静态编译 `wmt_probe_ctl`、`wmt_launcher_lite`、`stage15_wifi_scan`。
- `builtin-check`：检查 `System.map` 的 `mtk_wcn_wlan_gen4_init`、`mtk_wcn_wmt_wifi_init`，`vmlinux` 中的 `wext: drop cmd` 与 `built-in mode`，并断言生成树内没有 `wmt_drv.ko`、`wmt_chrdev_wifi.ko`、`wlan_drv_gen4m.ko`。
- 工件名保持 `stage15-wifi-probe-<run_id>-<attempt>`，供已有发布辅助脚本识别；包含日志、内核/DTB、探针工具与可选便携 `wpa_supplicant` 运行库。
- `wpa_supplicant` 下载步骤为可选，失败不阻塞内核/DTB/探针产物；该步骤使用固定版本与 SHA-256，但不具备时不影响 `builtin-check`。

`.github/workflows/panvk-v9-userspace.yml` 与 `atom-build.yml` 的 `release-bundle` job 仅在 `workflow_dispatch` 时运行：

- 在 ARM64 runner 上按 `panvk-v9/inputs.lock.env` 校验源码/补丁哈希，构建可选用户态 Vulkan ICD（`libvulkan_panvk_v9.so`，独立 SONAME 与独立 ICD JSON），并打包发布包与 overlay。
- 与内核镜像分离；不修改内核电源/频率/复位策略，也不默认安装到系统 Mesa 路径。
- `panvk-v9` 候选仍有实机验证要求，详见 `panvk-v9/README.md`。

> CI 是否通过以该分支最近一次 GitHub Actions 运行结果为准；CI 成功不能替代硬件验收。

## 3. 子系统状态

### 3.1 启动、显示、触控：可用

- 主线 7.3.8 可启动进入 Denial 桌面。
- 显示：MediaTek DRM + Samsung S6E8FC01 面板；正常背光/亮度策略，未恢复诊断期强制最大亮度。
- 触控：FocalTech FT3518 使用主线 `edt-ft5x06`；MT6875 的 I2C 控制器需向 `OFFSET_CLOCK_DIV` 写入分频（由 `i2c-mt65xx` MT6875 兼容路径处理，寄存器写回 `CLOCK_DIV=0x0202`），修复后 400 kHz 实际总线稳定，触摸上报约 180 Hz。
- 当前运行验证采用 `recovery` 分区启动；原厂 `boot` 分区未改写，作为回滚基线。CI 内核产物需要配合私有 initramfs/模板才能封装 recovery，这些东西不在仓库内。

### 3.2 CPU 调频：当前默认路线与历史实测

- 当前默认路线：主线 CCF 直写 ARMPLL/MCUCFG（发行版无关）；旧的 MCUPM/CSRAM 路线资料保留，可作为替代方案另行评估：
  - `clk-mt6875-mcucfg`（CPU PLL gang + MCUCFG 分频/mux）；
  - `mediatek-cpufreq` 的 MT6875 platform data；
  - 全 16 档真实 MT6875 OPP（取自这台测试设备的 Android `cpufreq_oppidx`，电压 code×10 µV；其他设备/批次/固件应重新核对）；
  - 供电：A55 → MT6315 Vproc2 + MT6359 `vsram_proc2`；A76 → MT6315 Vproc1 + MT6359 `vsram_proc1`；`sram_min_volt=750000`、`sram_max_volt=1000000`。
- OPP 范围：
  - A55：500000–2000000 kHz，600000–850000 µV；
  - A76：774000–2600000 kHz，600000–893750 µV。
- 本次记录时对应配置的分级 boost 行为（以当前树内 DTS/源码为准；以后合并其他版本时不要套用旧阶段名）：
  - 持续档：A55 1625 MHz / A76 2133 MHz；
  - 自动 boost：单簇忙触发，**Peak 5 s**（A55 2000 / A76 2600 MHz）→ **Mid 30 s**（A55 1812 / A76 2266 MHz）→ 自动回持续档；
  - 手动 boost：直接 Peak，保持 5 s 后回持续档（没有 Mid）；
  - 静默后重新武装；持续满载不重复触发（需安静期满足重新武装条件）。
- 历史实机记录（均来自这台 atom 测试机当时的条件）：
  - **Stage42**（五项：A76 单核、A55 单核、rearm 两轮、8 核 180 s、手动 boost）全部通过，`e=0/w=0`、boot_id 不变、无 SError/panic/复位；8 核稳态在 36.6 s 后保持 A55 1625 / A76 2133 MHz 到 180 s 结束。
  - **Stage38** 同持续档（A55 1625 / A76 2133 MHz）通过 8 核满载 **900.9 s** 验收，`e/w=0`、无复位；作为 900 s 稳定回退基线。
  - **Stage42 自身未跑 900 s**；不要把 Stage38 的 900 s 结果套到 Stage42 或其他后续配置上。
- 长时异常记录的适用范围：在这台测试机上，Stage39（A55 持续 1687 MHz）约 783 s 后掉电；Stage40（A76 持续 2266 MHz）约 287 s 自动复位；Stage41（A76 4 核 2433 MHz 单簇）约 218.5 s 后掉电复位。这些结果可能受当时电池电量/健康状态、USB 供电/连接状态、充电状态、环境温度等未完全隔离的因素影响，只作为该机单条件下的观察，不代表其他同型号设备必然出现或可复现，也不是 MT6875 平台的普适安全上限。当前树内配置采用保守默认工作点；其他设备或替代路线应独立验证后再调整。
- 未做/暂停：CPU 结温热保护、CCI DVFS、冷启动复测、1A 输入限流对照。旧的 MCUPM/CSRAM 路线资料、分支与文档全部保留，后续可另行重开。

### 3.3 GPU / Panfrost：部分验收（真实供电、八档 OPP、`mfg1` 总线保护；长时 runtime PM 待完整验收）

- GPU：Mali‑G57 MC5（5 个 shader core），Panfrost 硬件加速。
- 供电：真实 MT6315 `USID7 VBUCK1 / Vgpu`（300000–1193750 µV），由 `mali-supply`/MFG0 `domain-supply` 使用。
- 八档 OPP：358 / 440 / 523 / 605 / 688 / 772 / 855 / 902 MHz，对应 VGPU 562500 / 587500 / 600000 / 612500 / 625000 / 668750 / 700000 / 718750 µV。
- **`mfg1` 四组 AXI 总线保护已补回**（`drivers/pmdomain/mediatek/mt6875-pm-domains.h` 中 `MFG1.bp_cfg` 与 `include/linux/soc/mediatek/infracfg.h` 的寄存器/掩码）；这是原厂 MT6873/MT8192 同源驱动已有的断电前保护，缺失会导致 `mfg1` 正常关开后 GPU 硬挂。
- 当前证据：
  - 早期 Stage21b 的最低证据验收：两轮静止后触控/点击正常，128 次真实 devfreq 换频、八档全覆盖、硬件/VGPU 回读匹配、零 GPU fault/reset；但扰动诊断标记与夹频等限制使其只算部分验收。
  - Stage31 候选：补回 `mfg1` 四组总线保护后，在干净 `control=auto`、无夹频、无旧诊断常开 hold 下运行 440 s，128 次真实换频（54 升 74 降，八档与八档电压均出现），全 boot 无 `wait_ready fail`、`AS_ACTIVE` 卡住、`gpu sched timeout`、软/硬复位超时、GPU fault、WARNING、Oops/panic，用户确认正常使用；但真实 runtime suspend/resume 仍只有启动阶段 5 对，最后约 426 s 未再次 suspend。
- 结论：Stage31 是当前强正向候选，不是“长时反复 runtime PM 全部结案”。不要改写为完全稳定，也不要为了省事删除 `mfg1` 总线保护或开启 `GPU_PM_RT+CLK_DIS` 之类危险组合。
- 不修改电压/PLL 延时/PCW_CHG 语义/复位超时；`PCW_CHG`(bit31) 是触发位，不是未锁定证据。

### 3.4 音频输出：可用（ASP 路线）

- 链路：主扬声器由 CS35L41（I2C6，Halo）驱动；基础音频走 MT6359 + MT6875 AFE。CS35L41 使用已验证的 **ASP** 通路，不搬运厂商 4.14 私有 WM_ADSP/DSP 框架。
- 内核根据 PCM 硬件参数自动计算 SCLK：`slot_width = params_physical_width <= 16 ? 16 : 32`，`sclk = rate × 2 × slot_width`；只允许 `S16_LE`/`S24_LE`，不把采样率/格式写死在用户态。
- 实测通过：S16_LE 48 kHz（SCLK 1.536 MHz）、S24_LE 48 kHz（3.072 MHz）、S16_LE 44.1 kHz（1.4112 MHz）以及 PipeWire 默认协商（3.072 MHz）；扬声器实机可闻。
- 增益硬上限：Digital PCM ≤57（约 −9.5 dB，SX 原始控值 741）、Analog ≤1（约 +1.5 dB）；通过 `platform_max` 夹位，`snd_soc_limit_volume` 直接套 SX 控件会报 `-EINVAL`。
- 麦克风采集未实现：目前只有只读可行性评估，尚未添加 Capture 前端与 mic-type 配置。

### 3.5 Wi‑Fi：已验收并内建（单 STA）

- 源码来源：Linux 4.14.357 厂商 connectivity 子树（WMT 公共层、WLAN adaptor、gen4m）；在 7.3.8 主线树上配合 shim 编译为 `vmlinux` 一部分，不再使用外部 `.ko`，不依赖 kernel release/vermagic。
- 配置：`CONFIG_MTK_WIFI_CONNAC2X` 不启用，2x2 不启用（沿用原厂工作路径的 generic CONNAC2X 配置）；dedicated log、BTIF、测试/服务卸载关闭；`MTK_ANDROID_EMI` 走已验证的下载路径。
- 验收：2.4 GHz 与 5 GHz STA 关联；DHCP/网关/DNS/NTP/HTTPS；已连接态直接切换另一 SSID（5 次约 168–273 ms）；手动断开后重连（约 85–98 ms）及自动重连；首次打开列表可见其他 AP（初始扫描服务）。
- 关键修复：WEXT 丢弃已注销 netdevice 事件（systemd-resolved 的 `invalid ifindex 0` 消失）；内建 SDIO 重复注册返回 `-EBUSY` 容错；未配置 BT/GPS 返回 `-1` 不阻断 WLAN；AIS 新连接 pending 标记修复直连切换竞态。
- 已知非阻塞：`authSendDeauthFrame: No unused DEAUTH_INFO_T !`（限速池暂时用满，deauth 正常完成）；未配置 BT/GPS 时两行 `do common driver init failed, ret:-1`（日志误标）；vendor 历史编译告警。
- 限制：仅单 STA 验收；AP/热点、P2P/直连、吞吐、长时压测、休眠唤醒未专项验收。连接后新出现 AP 可能需要手动刷新；初始扫描 glue 依赖发行版自带 `iwctl`，缺失时安全跳过。

### 3.6 诊断与其他

- `mt6359-pmic-diag` debugfs 接口：OC 计数与原始寄存器读取；用于供电/复位诊断，不能当作热传感器。
- kdump：kconfig 已开 `KEXEC/KEXEC_FILE/CRASH_DUMP/CRASH_RESERVE/PROC_VMCORE`，`crashkernel` 保留区等需配合启动参数/设备树与用户态工具。kdump 能力验证过服务/`kexec_crash_loaded`，但不等同所有崩溃均可成功转储。

## 4. 未完成与不得外推

- 麦克风采集、蓝牙、GPS、摄像头、基带/蜂窝：未实现或未启用。
- Wi‑Fi AP/热点、P2P、吞吐基准、长时压力、休眠唤醒：未验收。
- GPU 长时间、多轮、反复 runtime suspend/resume 的完整验收：待继续；仅保留 Stage31 的正向初筛结果。
- CPU 热保护、CCI DVFS、冷启动复测、1A 输入限流对照：按 2026-12-29 决定收尾，未做。
- 历史 Stage42 记录中 900 s 8 核满载未单独跑；不要声称完成，也不要把历史阶段名当作永久“最新版”。
- 显示在特定电源管理路径下的个别闪烁/唤醒行为：遇到时按新日志单独立项，不与 GPU 作业超时混写。
- 完整刷机镜像、rootfs、固件/NVRAM 校准数据、PanVK 用户态最终实机验收：均不属于本源码仓库当前承诺；需要单独材料/步骤与验证。

## 5. 设备与资料纪律

- 当前只写 `recovery` 分区并回读校验；保持 `boot` 原厂内容，不写分区表。
- 不自动重启/关机；由用户手动启动测试系统。
- 串口调试默认 115200；实际启动 console 以镜像/DTS 为准。
- 不抢前台窗口、不自动弹出 GUI；界面测试由用户操作或明确授权。
- 未核实寄存器/时钟/供电/延时不得盲写；不伪造 compatible 让其他 SoC quirk 生效。
- 对外文档用中性技术口吻，不含个人信息、私有路径、截图、令牌或固件/根镜像二进制。

相关文档：

- [`AGENTS.md`](../AGENTS.md)：给后续 AI/维护者的工程约束、雷区和改动流程。
- [`wifi/README.md`](../wifi/README.md)：Wi‑Fi 来源、内建方式、验收明细和已知告警。
- [`panvk-v9/README.md`](../panvk-v9/README.md)：可选 PanVK v9 用户态 ICD 的输入锁定、构建、安装布局与验证要求。
- [`docs/legacy/PATCH-STATUS.md`](legacy/PATCH-STATUS.md)、[`docs/legacy/CONFLICT-ANALYSIS.md`](legacy/CONFLICT-ANALYSIS.md)：早期 bring-up 历史快照，不代表当前状态。
