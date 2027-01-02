# Atom MT6875 / Linux 7.3.8 项目状态

状态日期：2026-12-30

本文件是仓库中**唯一集中维护可变状态的文档**：当前默认路线与数值、实测边界、未完成项、分支/tag 现状、构建与 CI 说明都以这里为准。`AGENTS.md` 只保留长期稳定的工程规则与文件指针；`README.md` 只保留项目简介、快速构建、目录速览与长期边界。功能、默认值、实测结果或未完成项变化时，优先更新本文件。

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

### 本地构建

依赖（Debian/Ubuntu 示例）：`gcc-aarch64-linux-gnu`、`bc`、`bison`、`flex`、`libssl-dev`、`libelf-dev`、`device-tree-compiler`、`ccache`。

```sh
sudo apt-get update
sudo apt-get install -y gcc-aarch64-linux-gnu bc bison flex \
  libssl-dev libelf-dev device-tree-compiler ccache
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- atom_defconfig
make -j"$(nproc)" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
  CC="ccache aarch64-linux-gnu-gcc" HOSTCC="ccache gcc" \
  Image.gz mediatek/mt6875-atom-usb.dtb
```

- 主要产物：`arch/arm64/boot/Image.gz`、`arch/arm64/boot/dts/mediatek/mt6875-atom-usb.dtb`、`vmlinux`、`System.map`。
- 提交前清除构建产物（`.config`、`.o`、`.dtb`、`Image*`、`.ccache` 等），这些不入库。
- 当前默认配置采用 Wi‑Fi 内建（`mtk_wcn_wlan_gen4_init`、`mtk_wcn_wmt_wifi_init` 位于 `System.map`/`vmlinux`），不依赖外部 Wi‑Fi `.ko` 或 `uname -r`/vermagic；这是当前已验证路线，不等于其他模块化/驱动路线不存在。替代路线可作为独立方案评估，但需写清版本耦合与验证边界，不与当前默认配置混用。
- 当前内建方案及 iwd 的 AF_ALG 使用依赖 `CONFIG_CRYPTO_USER_API_*`、`KEY_DH_OPERATIONS` 等内建加密符号；改换加密/用户态路线时需重新核对依赖。
- 本地缺少交叉工具链时以 CI 验证，不能把“未编译”写成“已通过”。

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
- 工件名保持 `stage15-wifi-probe-<run_id>-<attempt>`，供已有发布辅助脚本识别（如 `tools/panvk-v9/assemble-release-bundle.sh` 与旧文档依赖它）；包含日志、内核/DTB、探针工具与 `builtin-check`/ccache 记录，不再附带便携 `wpa_supplicant` 运行库。不要随意改名。
- 阶段15 曾用 Arch Linux ARM 的 `wpa_supplicant`/OpenSSL/pcsclite 便携包在 Arch 测试 rootfs 上辅助联调；该可选下载步骤已移除，不属于内核、探针或当前发行版无关的 Wi‑Fi 路线（当前 Wi‑Fi 走内建驱动与 `iwd`）。
- 自动发布：`push` 到 `mainline-7.3.8` 后，`find-build` job 先按同一提交（`head_sha`）查找已成功的 `atom-build.yml` 运行及其未过期 `stage15-wifi-probe-*` artifact（例如功能分支 `workflow_dispatch` 的构建）：找到则直接复用（跳过 `kernel` job），找不到（例如 PR 合并产生新提交）则自动运行 `kernel` 构建。构建通过后 `publish-release` job 自动创建 annotated tag `kernel-v<ver>-u<UTC YYYYMMDD>T<UTC HHMMSS>Z-<9 位短哈希>`（例 `kernel-v7.3.8-u20261230T135500Z-4e1a2e54d`）并发布正式 GitHub Release（同 tag 已存在则跳过）。GitHub Releases 默认不按发布时间排序，而同名日期下按 tag/版本字符串排序；旧格式的哈希后缀随机，导致同日 Release 顺序错乱（如 `8bcc…` 排在最新发布前）。新格式的 `u` 前缀（UTC；ASCII 大于旧的 `r` 与数字开头后缀）与固定宽度 UTC 时间（commit committer date 用 `format-local` 转为 UTC）使今后的新发布始终排在最前并按时间倒序；旧 `kernel-v…-<日期>-<哈希>` 与中间过渡的 `r…` Release 不改名、不重打，旧的历史相对顺序保持不变。发布资产为所复用/本次构建的 `Image.gz`、`mt6875-atom-usb.dtb`、`atom-config-resolved.txt`、`builtin-check.txt`、`atom-build.log`、`SHA256SUMS.txt`，以及（构建产物含 `atom-rescue-fb` 且存在旧 boot 模板时）`atom-boot-UNTESTED.img`（64 MiB boot 镜像：取最近带 boot 镜像的旧 Release 作模板并提取其 ramdisk 作基础 initramfs，用当前 `init.sh`/重新打包后换入本次内核与 DTB；保持 UNTESTED 未实机验证；若复用产物缺该工具则跳过 boot 并在说明中注记）、`atom-recovery.img`（128 MiB recovery 镜像：以最近带 recovery 的旧 Release 作模板保留 AVB 元数据，用同一重打包 initramfs 与本次内核/DTB 生成；无模板时注记跳过）。说明只写本次更新说明（上一 `kernel-v*` tag 以来的非 merge 提交）、内核构建 CI 链接、附件与文档链接。自动发布含 boot/recovery 镜像（boot 仍 UNTESTED；recovery 新构建的本次打包未单独实机验证）。PR 与 `workflow_dispatch` 不触发自动发布；复用时 Release 说明中的「内核构建 CI」链接指向被复用的 run。

`.github/workflows/panvk-v9-userspace.yml` 与 `atom-build.yml` 的 `release-bundle` job 仅在 `workflow_dispatch` 时运行：

- 在 ARM64 runner 上按 `panvk-v9/inputs.lock.env` 校验源码/补丁哈希，构建可选用户态 Vulkan ICD（`libvulkan_panvk_v9.so`，独立 SONAME 与独立 ICD JSON），并打包发布包与 overlay。
- 与内核镜像分离；不修改内核电源/频率/复位策略，也不默认安装到系统 Mesa 路径。
- `panvk-v9` 候选仍有实机验证要求，详见 `panvk-v9/README.md`。

> CI 是否通过以该分支最近一次 GitHub Actions 运行结果为准；CI 成功不能替代硬件验收。

## 3. 子系统状态

### 3.1 启动、显示、触控：可用

- 主线 7.3.8 可启动进入 Denial 桌面。
- 显示当前路线：MediaTek DRM + Samsung S6E8FC01 面板；正常背光/亮度策略，不使用诊断期强制最大亮度的补丁。其他面板驱动/背光策略如有独立验证可另行评估。
- 触控当前路线：FocalTech FT3518 使用主线 `edt-ft5x06`（无独立 FT3518 Kconfig）与显式 400 kHz I2C；MT6875 的 I2C 控制器需向 `OFFSET_CLOCK_DIV` 写入分频（由 `i2c-mt65xx` MT6875 兼容路径处理，寄存器写回 `CLOCK_DIV=0x0202`），修复后 400 kHz 实际总线稳定，触摸上报约 180 Hz。其他匹配的触控驱动/绑定、I2C 时钟树/频率的其他修法，以及 100 kHz 降速或其他分频作为诊断或临时方案也可另行评估；替代方案需验证吞吐、丢帧与稳定性。
- 设备树当前为原生独立 MT6875 DTS（不 include MT8192），复用上游驱动时按其 match 名绑定（如 `mediatek,mt6873-pinctrl`）；其他经核实且不依赖伪造 compatible 的绑定/复用方式也可评估。
- 当前运行验证采用 `recovery` 分区启动；原厂 `boot` 分区未改写，作为回滚基线。可发布两种镜像：recovery 版（128 MiB）与 boot 版（64 MiB，MTK bootimg v2）；boot 版仅做结构校验、未经实机验证，发布时须标注 `UNTESTED`。
- initramfs 的 init、rootfs 自动发现、救援画面与打包工具源码在 `tools/atom-boot/`（busybox 基础 cpio、模板镜像与 rootfs 仍需本地提供）：启动时按 rootfs 内容标记自动发现 ext4 分区（`README-ATOM-ROOTFS.txt` / `etc/atom-rootfs-release`，或 `etc/os-release` + `sbin/init`），不写死 UUID、盘符或分区大小；挂载 rw 后调用 rootfs 自带的 `resize2fs` 尝试在线扩容（已满时 no-op、rc=0）。找不到 rootfs 或 cmdline 带 `atom.rescue=1` 时不 switch_root：`/dev/fb0` 绘制救援提示（只写设备侧 `ttyGS0 (CDC ACM)` 与 `ttyS0`，不含随主机变化的端口名/号），并在 configfs 创建救援专用 USB CDC ACM gadget 提供 `ttyGS0` 交互 shell（主机侧串行端口由操作系统动态分配）；另有硬件 UART `ttyS0`（cmdline 固定 921600 bps、8N1）。2026-12-24 rootfs 当前为 8 GiB ext4，更小分区需另行重建 rootfs，本轮未做。
- 2026-12-30 实机验证（recovery，内核 `7.3.8-g0e5cbcd0c992`，boot_id `da98ba3d-8241-43db-8402-60ab9c0e76de`）：`atom-init: rootfs auto` 命中 `/dev/sdc60`、挂载 rw、`resize2fs` rc=0；根分区 `/dev/sdc60 ext4 rw`，`atom-denial`/`atom-wifi-load`/`iwd` active、`wlan0 UP`，无 Oops/Fatal。强制 `atom.rescue=1` 时屏幕救援提示可见，USB CDC ACM `ttyGS0` 在主机动态枚举（实测不同启动被分配过不同编号）并验证 root shell、`/newroot` 未挂载。boot 版未实机测试。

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
- 替代路线：其他基于同等硬件约束的 cpufreq 驱动、governor/boost 策略或不同 OPP/电压映射也可另行评估。当前 CCF 路线与分级 boost 是该阶段已验证的默认实现，不是唯一方案；替代路线需独立完成供电、频率与稳定性验证。

### 3.3 GPU / Panfrost：部分验收（真实供电、八档 OPP、`mfg1` 总线保护；长时 runtime PM 待完整验收）

- GPU：Mali‑G57 MC5（5 个 shader core），Panfrost 硬件加速。
- 供电：真实 MT6315 `USID7 VBUCK1 / Vgpu`（300000–1193750 µV），由 `mali-supply`/MFG0 `domain-supply` 使用。
- 八档 OPP：358 / 440 / 523 / 605 / 688 / 772 / 855 / 902 MHz，对应 VGPU 562500 / 587500 / 600000 / 612500 / 625000 / 668750 / 700000 / 718750 µV。
- **`mfg1` 四组 AXI 总线保护已补回**（`drivers/pmdomain/mediatek/mt6875-pm-domains.h` 中 `MFG1.bp_cfg` 与 `include/linux/soc/mediatek/infracfg.h` 的寄存器/掩码）；这是原厂 MT6873/MT8192 同源驱动已有的断电前保护，缺失会导致 `mfg1` 正常关开后 GPU 硬挂。
- 当前证据：
  - 早期 Stage21b 的最低证据验收：两轮静止后触控/点击正常，128 次真实 devfreq 换频、八档全覆盖、硬件/VGPU 回读匹配、零 GPU fault/reset；但扰动诊断标记与夹频等限制使其只算部分验收。
  - Stage31 候选：补回 `mfg1` 四组总线保护后，在干净 `control=auto`、无夹频、无旧诊断常开 hold 下运行 440 s，128 次真实换频（54 升 74 降，八档与八档电压均出现），全 boot 无 `wait_ready fail`、`AS_ACTIVE` 卡住、`gpu sched timeout`、软/硬复位超时、GPU fault、WARNING、Oops/panic，用户确认正常使用；但真实 runtime suspend/resume 仍只有启动阶段 5 对，最后约 426 s 未再次 suspend。
- 结论：Stage31 是当前强正向候选，不是“长时反复 runtime PM 全部结案”。不要改写为完全稳定，也不要为省事删除 `mfg1` 总线保护，或在未重新验证前直接启用历史出现过问题的 `GPU_PM_RT+CLK_DIS` 组合。
- 当前默认让 `mfg1` 正常关开；`mfg1` 四组 AXI 总线保护是避免已知硬挂的关键修复，来自原厂同源序列。若尝试其他电源保持/管理路线（不同保持域、不同断电/上电序列或由其他组件接管），应在独立实验分支完整验证后再评估，未经测试不要删除、重排或跳过保护序列。
- 历史测试中同时硬开 `GPU_PM_RT` 与 `CLK_DIS` 出现过问题（该机当时条件下的观察），当前默认避开该组合并优先评估 `GPU_PM_RT | VREG_OFF` 等方案；这不是对所有时序组合的普适结论。VGPU/VSRAM 电压、PLL 延时与复位超时在缺少硬件依据时不要盲改。
- PanVK 是独立用户态 ICD 候选，当前不编入内核（见 `panvk-v9/README.md`）；其他用户态/ICD 集成方式也可评估，但不建议为迁就用户态测试而改动默认内核电源策略。
- 不修改电压/PLL 延时/PCW_CHG 语义/复位超时；`PCW_CHG`(bit31) 是触发位，不是未锁定证据。

### 3.4 音频输出：可用（ASP 路线）

- 链路：主扬声器由 CS35L41（I2C6，Halo）驱动；基础音频走 MT6359 + MT6875 AFE。CS35L41 使用已验证的 **ASP** 通路，不搬运厂商 4.14 私有 WM_ADSP/DSP 框架。
- 内核根据 PCM 硬件参数自动计算 SCLK：`slot_width = params_physical_width <= 16 ? 16 : 32`，`sclk = rate × 2 × slot_width`；只允许 `S16_LE`/`S24_LE`，不把采样率/格式写死在用户态。
- 实测通过：S16_LE 48 kHz（SCLK 1.536 MHz）、S24_LE 48 kHz（3.072 MHz）、S16_LE 44.1 kHz（1.4112 MHz）以及 PipeWire 默认协商（3.072 MHz）；扬声器实机可闻。
- 增益硬上限：Digital PCM ≤57（约 −9.5 dB，SX 原始控值 741）、Analog ≤1（约 +1.5 dB）；通过 `platform_max` 夹位，`snd_soc_limit_volume` 直接套 SX 控件会报 `-EINVAL`。
- 麦克风采集未实现：目前只有只读可行性评估，尚未添加 Capture 前端与 mic-type 配置。
- 替代路线：DSP 保护/直通路线并非排除，但需要匹配固件、主线 `cs_dsp` 兼容驱动与独立验证；其他安全路由、校准或限幅实现也可作为候选。
- 用户态不写死格式/采样率/声道：当前由内核按硬件能力自动计算 SCLK；若采用固定格式或用户态 DSP 等替代方案，应限定适用范围并验证格式/速率，不当成核心默认。
- 当前未搬运原厂 `audio_device` EQ/DRC 参数，因为没有可靠转换依据；若后续有参数解析或实测校准依据可另行评估。codec 有 capture 能力本身不构成麦克风可用证据。

### 3.5 Wi‑Fi：已验收并内建（单 STA）

- 源码来源：Linux 4.14.357 厂商 connectivity 子树（WMT 公共层、WLAN adaptor、gen4m）；在 7.3.8 主线树上配合 shim 编译为 `vmlinux` 一部分，不再使用外部 `.ko`，不依赖 kernel release/vermagic。
- 配置：`CONFIG_MTK_WIFI_CONNAC2X` 不启用，2x2 不启用（沿用原厂工作路径的 generic CONNAC2X 配置）；dedicated log、BTIF、测试/服务卸载关闭；`MTK_ANDROID_EMI` 走已验证的下载路径。
- 全源码构建修复（2026-12-30）：`common/Makefile` 去除 `CONFIG_MTK_COMBO_CHIP` 的单引号后再匹配 `CONSYS_%`，确保 `common_main/platform/mt6873.o`（强 `mtk_wcn_get_consys_ic_ops`/`consys_ic_ops`）及 `MTK_WCN_SOC_CHIP_SUPPORT`、`MTK_WCN_WLAN_GEN2` 编译生效；`builtin-check` 断言该对象存在。漏编时弱实现返回 NULL，会在 `wmt_probe_ctl init` 的 `mtk_wmt_probe` 处触发空指针 Oops。该修复已实机验证（CI `52694516569` 日志确认 `mt6873.o` 编译、`builtin-check PASS`；启动后 `atom-wifi-load` active、`wlan0 UP`、无 Oops）。
- 验收：2.4 GHz 与 5 GHz STA 关联；DHCP/网关/DNS/NTP/HTTPS；已连接态直接切换另一 SSID（5 次约 168–273 ms）；手动断开后重连（约 85–98 ms）及自动重连；首次打开列表可见其他 AP（初始扫描服务）。
- 关键修复：WEXT 丢弃已注销 netdevice 事件（systemd-resolved 的 `invalid ifindex 0` 消失）；内建 SDIO 重复注册返回 `-EBUSY` 容错；未配置 BT/GPS 返回 `-1` 不阻断 WLAN；AIS 新连接 pending 标记修复直连切换竞态。
- 已知非阻塞：`authSendDeauthFrame: No unused DEAUTH_INFO_T !`（限速池暂时用满，deauth 正常完成）；未配置 BT/GPS 时两行 `do common driver init failed, ret:-1`（日志误标）；vendor 历史编译告警。
- 限制：仅单 STA 验收；AP/热点、P2P/直连、吞吐、长时压测、休眠唤醒未专项验收。连接后新出现 AP 可能需要手动刷新；初始扫描 glue 依赖发行版自带 `iwctl`，缺失时安全跳过。
- 替代路线：更新版本的厂商驱动/固件、其他上游 Linux WLAN 框架，或明确接受版本耦合且独立隔离的模块化打包方式，都可作为候选；当前配置只是这台设备上已验证的默认，不代表其他板卡/固件必须采用相同开关组合。`CONFIG_MTK_WIFI_CONNAC2X`/2x2 不要当作简单“修配置”直接改为 1；若切换配置/驱动路线，应作为独立实验重新验证 EMI 与固件路径。不要照搬 MT6789/MT6885/MT6893 的 conninfra/EMI 表。

### 3.6 诊断与其他

- `mt6359-pmic-diag` debugfs 接口：OC 计数与原始寄存器读取；用于供电/复位诊断，不能当作热传感器。
- kdump：kconfig 已开 `KEXEC/KEXEC_FILE/CRASH_DUMP/CRASH_RESERVE/PROC_VMCORE`，`crashkernel` 保留区等需配合启动参数/设备树与用户态工具。kdump 能力验证过服务/`kexec_crash_loaded`，但不等同所有崩溃均可成功转储。

### 3.7 USB Host / Type-C 角色切换与 5 V PD 充电输入限流：USB2 Host、角色往返与 TCPM→AICR 联动已实机验证

- `mainline-7.3.8` 已合入原实验分支 `dt/usb-host-otg`：`mtu3` 改为 `dr_mode = "otg"` 并启用 `usb-role-switch`（默认角色 `peripheral`），由 `mtu3` 的 `vbus-supply = <&mt6360_otg_vbus>` 在 host 角色时供电；`atom_xhci` 保留 `vusb33-supply`、不声明 `vbus-supply`，避免 xHCI 探测时提前占用 OTG 升压；两处均以 `mediatek,u3p-dis-msk = <0x1>` 关闭未使用的 U3 端口。`mt6875.dtsi` 增加 `atom_xhci`（`mediatek,mt6873-xhci` 回退 `mediatek,mtk-xhci`），板级启用；`mt6360-tcpc` 的 `PD_IRQB` 改为低电平触发，`connector` 补 `power-role`/`data-role`/`try-power-role`/`self-powered`、`pd-disable`、`typec-power-opmode` 以及到 `mtu3` 的 graph 连接；`mtu3` 驱动补 `vbus_on` 状态去抖、角色切换时同步 T-PHY mode、仅 host-only 模式在探测阶段开 VBUS，以及角色切换时先卸载 xHCI 子设备再切到 device、切回 host 后重新启用 host IP 并重新注册 xHCI 子设备（避免 HCD 向已交给 gadget 的控制器提交命令）。
- 端口能力边界：本机 USB-C 仅 USB 2.0（公开规格与评测一致；实机 Android 设备树也没有 `usb_c_pinctrl` SuperSpeed mux/redriver 节点），USB3 SuperSpeed 及 vendor `usb_c_pinctrl`/U3 redriver 在本机不适用，不是待办缺口。
- `usb_boost_manager`：atom 原厂 DT 的 `boost_period = <0>`，vendor 驱动的周期性 boost/WDT 工作不启用；其开 OTG 时实际执行的是把 OTG 限流设为 1.1 A。主线在 `mt6360_charger.c` 补 OTG current limit 调节并用 DT `regulator-max-microamp = <1100000>` 对齐；该改动随 `dt/usb-host-otg` 分支测试镜像在实机完成过 OTG U 盘枚举（regulator 无报错），但未直接回读 OTG OC 寄存器数值。`ssusb_ip_sleep`（vendor 的 IP sleep 唤醒 EINT 包装）未移植；基础 USB 不依赖它，低功耗唤醒未验证。
- USB PD：已从 `pd-disable` 改为固定 5 V PD PDO（source 5 V/1 A、sink 5 V/2 A、`op-sink-microwatt = <10000000>`），仅 5 V 不涉及高压快充策略。2026-12-30 用测试 recovery（内核 `7.3.8-g9ad925007ca8`）配 C-to-C 充电宝实机采样：`tcpm-source-psy` 在线的 78 个采样点全部为 `online=1, voltage_now=5000000, current_now=2000000`、`power_role=sink`，即 5 V/2 A PD 合同成立；同期 `mt6360-chg` 始终 `usb_type=SDP, input_current_limit=500000`（硬件默认 500 mA，驱动未与 TCPM 联动），而 `battery` 为 4.31–4.34 V、`mt6360-chg` 77/78 个在线点为 `Full`、充电电流仅 5–7.5 mA，说明当时观察到的约 0.3 A 输入主要来自已充满的电池与系统负载，不是 PD 协商失败。采样归档在测试工作目录 `D:\AAPP\usb-pd-test-20261230`。
- 输入限流联动（分支 `usb-pd-input-limit`，基于 `dt/usb-host-otg` 的 `9ad925007`，提交 `5984c48a3`）：`mt6360_charger` 注册 power_supply notifier 并按“类型 USB 且 `usb_types` 含 PD”识别 TCPM psy，在其 `current_max`/在线状态变化时把协商电流按 50 mA 向下取整写入 AICR（上限 3.25 A、下限 100 mA）；TCPM 离线或不存在时回落 SDP 500 mA，写后读回校验。probe 时补一次初始同步以覆盖 TCPM 先注册的情况。9 V 以上快充、PPS/私有快充协议与完整充电策略仍未实现。
- 输入限流联动实机验收（2026-12-31，测试内核 `7.3.8-g5984c48a39fc`，电量 65% 启动，76 个采样）：插入 C-to-C 充电宝后 `tcpm-source-psy` 为 5 V/2 A，`mt6360-chg` 为 `online=1`、`Charging/Fast`、`input_current_limit=2000000`（journal 记录 AICR 500→3000→2000 mA；3000 mA 为 PD 显式协商前 TCPM 默认的 Type-C 3 A 限值，合同完成后降为 2 A），电池由 4.07 V 充至约 4.12 V、充电电流 495–497.5 mA（前一轮满电时仅 5–7.5 mA）；拔出后 `input_current_limit` 回落 `500000`，重插恢复 `2000000`，最终拔出再次回落 `500000`。现场观测静止输入约 5.1 V/0.7 A、开软件最高 5 V/1.7 A，均低于 2 A 输入上限，与“电池约 0.5 A 充电 + 系统负载”一致。剩余瓶颈：`mt6360-chg constant_charge_current=500000`（ICHG 为硬件默认 500 mA，probe 未设置），因此电池充电电流被限制在约 0.5 A；动态提高 ICHG 的充电策略、电量计、热管理与 9 V+/私有快充仍未实现。本轮未单独复测纯 SDP（PC USB-A）保持 500 mA 与 OTG 在新内核上的回归（OTG 已在先前内核验证）。采样与 journal 归档在测试工作目录 `D:\AAPP\usb-pd-limit-20261231`。
- 电池充电电流（实验分支 `charger-ichg-2a`，基于 `cd181d4dc`，**已实机验证通过；未合入默认分支，等待用户确认**）：`mt6360_charger` 在 probe 通过 `monitored-battery` 读取 `battery_profile` 的 `constant-charge-current-max-microamp`（2,000,000 uA），按 100 mA 向下取整写入 ICHG 并回读校验；无 battery profile 时保持硬件默认 500 mA。仅改 ICHG，CV 仍为硬件默认 4.35 V、IEOC 仍为 250 mA；不做动态温控/JEITA。依据：原厂 `vendor-base.dts` 的 `mt6360_pmu_chg.chg` 节点 `ichg = <0x1e8480>`（2 A）、`cv = 0x43e6d0`（4.45 V）；22.5 W/10 V 快充需另立任务移植原厂快充协议（`SwitchCharging2`/PE/PPS 等），不在该实验分支范围。实机验收（2026-12-31，测试内核 `7.3.8-g4e085df00b23`，56% 电量启动，473 个采样）：开机即 `constant_charge_current=2000000`；插线后 `Charging/Fast`、`input_current_limit=2000000`、tcpm 5 V/2 A，电池电压 4.25→4.33 V、充电电流 1.6–1.8 A（受 2 A 输入上限与系统负载影响），电池温度 28.9–32.1°C 稳定，充电宝显示 5.1 V/2 A。该分支尚未合入 `mainline-7.3.8`。
- MT6360 22.5W 私有快充移植（实验分支 `charger-fastcharge`，基于 `cd181d4dc`，未合入默认分支、无 Release）：v4 测试 recovery（sha256 `10a82bf8…`，commit `19f50cbea`）证实 i2c9 通道偏移 0x100 修复有效，bq2597x 与 xmusb350 只读探测均读通（Part Num 0、charger type 0x03、error state 0x00、无寄存器写）；但启动到 initramfs 早期 CPU0 卡死（CRTC vblank wait timed out 后 RCU stall，未进 rootfs，USB ACM 不出现）。v5 已做只读最小化（不注册 charger IRQ/唤醒/debugfs/sysfs）、mtk-i2c 中断计数与风暴屏蔽兜底、init 进度日志；2027-01-01 v5（commit `21bb328cd`，CI `53149944818`，recovery `7b88506a…`）实机验证通过：正常进入 Arch，bq2597x 与 xmusb350 只读探测均成功、无寄存器写、无 Oops/RCU stall/vblank 超时、i2c9 中断 206 次稳定，电池 `Charging`；用户实测息屏后短按电源键可息屏/亮屏且不关机，亮屏后输入密码可回桌面。详见 `docs/FASTCHARGE-BOMB-PORT.md` 第 6 节。P3 第一片（提交 `7e990e396`，CI `53153094883` kernel success）：主线 mt6360_charger 增加 DT 属性 `mediatek,charger-class-backend` 门控的 charger_class 后端（`primary_chg`），当前 DTS 未启用；vendor 栈接线与实机待续，详见同文档第 7 节。P3 接线（提交 `77c2bbfaf` 桥接、`ea4fed405` DTS，CI `53154375044`/`53155216337` kernel success）已完成并构建 v6 recovery `d86db9ac…`（启用 charger_class 后端、xmusb350 全功能、vendor `mediatek,charger` SwitchCharging2 节点；bq2597x 仍只读）。v6 首次实机两次自动关机，根因 vendor 充电线程的 `pmic_is_battery_exist()` weak 桩返回 false 触发 `orderly_poweroff`（未到 rootfs）；已在桥接强实现该函数及 `upmu_get_rgs_chrdet`/`upmu_is_chr_det`（提交 `d1f6f5d13`），构建 v7 待再测，详见同文档第 8 节。
 2027-01-02 续（分支 `charger-fastcharge`）：v13（`8d2e4bc02`）带 PC 线实机通过 vendor 接管 5V：xmusb350 type 0x03 SDP→桥接→mtk_charger_int_handler 唤醒→SwitchCharging2，mt6360 Charging ICHG/AICR/CV≈500mA/500mA/4450mV，电池净充约 222mA；同 boot 热插拔正常（拔 PC 回 Discharging，再插小米充电宝识别 type 0x01 DCP/OCP→STANDARD_CHARGER=4，ICL=1.6A ICHG=2A CV=4.45V；拔后回 Discharging，换回 PC 恢复 SDP）；无 VBUS 启动（未插线进桌面）首次热插仍失败。v14（`902c4a9e7`，DTS `richtek,vinovp-microvolt=11V`、sink-pdos 增 9V/2A fixed + PPS APDO 3.3–11V/2A）实机：同一 C-to-C 小米充电宝自动协商 9V/2A PD 固定档（tcpm 44 次采样 `VOLTAGE_NOW=9000000 CURRENT_MAX=2000000`，ADC 实测 8.962V；vendor `VChr=9000`，mt6360 ICL=1.5A ICHG=2A CV=4.45V Charging，无 OVP）；显式写 `online=2` 激活标准 PPS 后写 `voltage_now=9600000`、`current_now=1500000` 均 rc=0，MT6360 ADC `vbusdiv2` 实测 9.572–9.575V（充电宝屏显约 9.7V），保持 6s 稳定后写 `online=1` 回退 9V/2A、ADC 8.967V；电量近满电池 Full，电流仅几 mA。当前仅为「主线 TCPM 标准 PD/PPS 升压 + MT6360 开关充电」，bq2597x 电荷泵仍只读未参与；PPS 仅显式 sysfs 写入触发，未纳入自动充电策略。 按用户提示继续验证 MiPPS 10V/2.25A 档：`online=2` 后源 APDO 读回 5–11V/5A；写 `voltage_now=10000000`、`current_now=2250000` 均 rc=0，tcpm 稳定读回 10.0V/2.25A；MT6360 ADC `vbusdiv5` 实测 9.943–9.968V（屏显 10.1V），回退后 9V/2A 且 `vbusdiv5` 8.943V；`vbusdiv2` 在 10V 溢出返回 0，bq2597x `ti_bus_voltage` 在高压下仍报 4858mV 不可用作实测。电池近满 Full 仅 7.5mA~0.2A，bq2597x 电荷泵仍未启用；协议与高压 VBUS 已验证，22.5W 实际大电流待泵直充与低电量验证。v15 阶段1（提交 `84f98e736`，CI `53180593754` kernel success/builtin-check PASS，recovery `p2-image/atom-recovery-v15.img` sha256 `70b8a366…876e` 已写入并回读一致、boot 未动、手机在 Android）：仅删 bq2597x `ti,read-only-probe`；驱动强制 CHG_EN=0 并回读（probe/init 后、suspend/remove/shutdown）、不申请 IRQ、封死 `charging_enabled=1`（-EPERM）与 registers 写（0444）、`pump_enable=1` 返回 EOPNOTSUPP、`pump_status=inactive stage1`、导出恒 false 的 `bq2597x_pump_active()`；MT6360 `mt6360_cc_enable` 加 en&&pump_active→-EBUSY 互锁（阶段1不触发）；保护阈值/disable 项保持 vendor 原值未收紧，泵仍未启用；阶段1 已实机验收 PASS（2027-01-02，内核 7.3.8-g84f98e736b3c，boot_id 0c154143-ad68-46b9-b087-58aef2053dca）：bq2597x read-only probe=0、Part Num 0、无 Oops/i2c 错、无 IRQ 注册；寄存器与报告 §2.2 全部一致（REG0x0C=0x07 bit7=0、REG0x0B=0x44 bit2=1、REG0x0F=0xC9、REG0x12=0x47、ADC 0x14=0xA8/0x15=0x27）；pump_status=inactive stage1，写 pump_enable=1 返回 rc=1、charging_enabled=1 返回 rc=1；ADC 实时刷新（PC 5V 时 bus 4769mV/0mA、bat 4002mV/194mA）；用户特意放电后做 9V 充电宝回归：TCPM 9V/2A，MT6360 ICL=1.5A ICHG=2A CV=4.45V Charging，电池约 1.95A/4.34V，bq 全程 en=0、bus_current=0、alarm/fault=0，无异常。详见 FASTCHARGE-BOMB-PORT.md 第19节。v16 阶段2（提交 416a72965+788839bb5+5dcc7d185，CI 53254292151 kernel success/builtin-check PASS，recovery `7b824c72…3b03` 已刷入回读一致、boot 未动）：bq2597x 实现 pump_enable 受控启泵（TCPM ONLINE=2+合同/VBAT 窗口/battery TEMP 毫摄氏度检查、先互锁并关 MT6360、CHG_EN 回读、100ms 监控 IBUS≤1600mA/IBAT≤2000mA/VBUS 动态窗口/5s 硬超时/故障停泵、MT6360 charger current 写入 active 时 -EBUSY、suspend/shutdown/remove 强制停泵，debugfs skip_* 写口删除）；DTS 启用 BAT OVP alarm 与 die-therm、收紧阈值（bat-ocp 4000/3000, bus-ovp 11000/10500, bus-ocp 2000/1700），bat/bus therm 外部 TS 仍禁用由软件温度监控兜底。v16 两次实机验证确认拒绝路径 PASS（近满电池 VBAT 脉冲摆动 ±35mV 使 ±20mV 启动窗口无法满足，属测试条件问题）；发现并修复 TCPM detach 失明 bug（tcpci_init 重初始化后 ALERT_MASK 未写回芯片，637bd0260）；新增泵闭环 PPS 降档（monitor 每 500ms 跟踪 2×VBAT+300mV，a7a34540f）。v17（CI 53267275972 success，recovery `c62777b0…f309` 已刷入回读一致、boot 未动）待中电量（<50%）实机启泵首测与 TCPM 重接入回归。v14 recovery `2cf9b412…1616` 已只刷并回读一致，boot 未动。
- 实机记录（2026-12-30，v5 recovery `0fca1f3a…8bfe6a82`，内核 `7.3.8-gf6c0b3d7c663`）：Arch 正常启动；uptime 144.7 s 插入 USB-C OTG 转接头 + SanDisk Extreme Pro（`0781:5588`）时 Type-C 变为 `data_role=[host]`、`power_role=[source]`、`role=host`，xHCI 以 High-Speed（480 Mbps，USB2 回落）枚举为 `usb-storage`（`usb 1-1: new high-speed USB device number 2 using xhci-mtk`、`usb-storage 1-1:1.0: USB Mass Storage device detected`、`scsi host1`）；拔出后 xHCI 子设备正常卸载并切回 device；再次插入后第二次枚举成功，再次拔出仍正常卸载。全程无 `Timeout while waiting for evaluate context`、`HC died` 或 Oops。
- 期间修复：早期 v4 在拔出 OTG 切回 device 时，mtu3 先切走 port0，USB 核心仍经 xHCI 发 Evaluate Context 命令导致超时并判 HC dead；`f6c0b3d7c` 让角色切换在 host→device 前先卸载 xHCI 子设备、device→host 后再重新启用 host IP 并注册 xHCI。分支 CI run `52745742029`（`f6c0b3d7c`）成功且 `builtin-check PASS`。

## 4. 未完成与不得外推

以下仅是当前仓库的进度与现有证据范围，不代表不存在其他实现路线。

- 麦克风采集：仅完成只读可行性评估，采集 DRI/前端与 DTS 修改未实施。蓝牙、GPS、摄像头、基带/蜂窝：未移植或未启用。
- USB Host / Type-C 角色切换：USB2 High-Speed Host 枚举与 host↔device↔host 往返已实机验证（SanDisk Extreme Pro 以 480 Mbps 枚举为 usb-storage，两轮插拔无 xHCI 超时）；本机端口仅 USB 2.0，USB3 SuperSpeed 不适用；OTG 1.1 A 限流与 5 V 固定 PDO PD 已随测试镜像实机跑通（PD 合同 5 V/2 A 成立；满电条件下实测约 0.3 A，65% 电量下静止约 0.7 A、开软件最高 1.7 A）；TCPM→AICR 联动已实机验证（2 A 输入上限生效，拔插回落/重设正确），但电池充电电流仍受 ICHG 硬件默认 500 mA 限制；`charger-ichg-2a` 实验分支将 ICHG 初始化为电池配置的 2 A，已实机验证 56% 电量下充电电流 1.6–1.8 A、温度 28.9–32.1°C、充电宝显示 5.1 V/2 A（**未合入默认、等待用户确认**）；9 V+ 快充/私有快充策略、动态温控 ICHG 充电策略、电量计、软件热管理、纯 SDP 与 OTG 本轮回归、长时热插拔压力、外设吞吐、其他设备类型与正常系统 gadget（除 recovery CDC ACM）未测试或未实现。
- Wi‑Fi AP/热点、P2P、吞吐基准、长时压力、休眠唤醒：未验收。
- GPU 长时间、多轮、反复 runtime suspend/resume 的完整验收：待继续；仅保留 Stage31 的正向初筛结果。
- CPU 热保护、CCI DVFS、冷启动复测、1A 输入限流对照：按 2026-12-29 决定收尾，未做。
- 历史 Stage42 记录中 900 s 8 核满载未单独跑；不要声称完成，也不要把历史阶段名当作永久“最新版”。
- 显示在特定电源管理路径下的个别闪烁/唤醒行为：遇到时按新日志单独立项，不与 GPU 作业超时混写。
- 完整刷机镜像、rootfs、固件/NVRAM 校准数据、PanVK 用户态最终实机验收：均不属于本源码仓库当前承诺；需要单独材料/步骤与验证。CI 的 `Image.gz` + DTB 不是可直接刷入的镜像；recovery/boot 镜像还需用 `tools/atom-boot/` 打包器配合本地基础 initramfs、模板镜像与 rootfs 生成，这些私有输入不入库。

## 5. 设备与资料纪律

- 当前只写 `recovery` 分区并回读校验；保持 `boot` 原厂内容，不写分区表。
- 不自动重启/关机；由用户手动启动测试系统。
- 串口调试默认 115200；实际启动 console 以镜像/DTS 为准。
- 不抢前台窗口、不自动弹出 GUI；界面测试由用户操作或明确授权。
- 未核实寄存器/时钟/供电/延时不得盲写；不伪造 compatible 让其他 SoC quirk 生效。
- 对外文档用中性技术口吻，不含个人信息、私有路径、截图、令牌或固件/根镜像二进制。

相关文档：

- [`AGENTS.md`](../AGENTS.md)：给后续 AI/维护者的工程约束、雷区和改动流程。
- [`docs/DT-GAP-ANALYSIS.md`](DT-GAP-ANALYSIS.md)：主线设备树与原厂 vendor DT 的缺口对照（2026-12-30 快照），以及“先加 disabled 节点”的可行性分析。
- [`docs/PARTITIONING-AND-RESCUE.md`](PARTITIONING-AND-RESCUE.md)：首次创建 `linuxdata`、写入 rootfs/recovery、救援模式与分层救砖流程。
- [`wifi/README.md`](../wifi/README.md)：Wi‑Fi 来源、内建方式、验收明细和已知告警。
- [`panvk-v9/README.md`](../panvk-v9/README.md)：可选 PanVK v9 用户态 ICD 的输入锁定、构建、安装布局与验证要求。
- [`docs/legacy/PATCH-STATUS.md`](legacy/PATCH-STATUS.md)、[`docs/legacy/CONFLICT-ANALYSIS.md`](legacy/CONFLICT-ANALYSIS.md)：早期 bring-up 历史快照，不代表当前状态。
