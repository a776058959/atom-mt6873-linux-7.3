# AGENTS.md — Atom MT6875 Linux 7.3.8

本文件面向后续维护者与 AI Agent。开始修改前先读本文件、[`docs/STATUS.md`](docs/STATUS.md) 和相关的子系统 README；状态描述以当前分支源码与最近一次 CI/实机证据为准。本文件记录的是当前仓库的默认实现、实测边界与工程取舍，**不是唯一可行方案**；其他经过充分验证的路线可以在独立分支评估，文中“当前/默认”不等于排斥替代实现。

## 项目身份

- 设备：Redmi 10X 5G（型号 `M2004J7AC`，代号 `atom`，设备树/主板标识 `pearl`）。
- SoC：营销名天玑 820，软件平台标识 **MT6875**，大量可复用上游代码仍使用平台名 **mt6873**。
- 关键硬件：ARM64 8 核（4×Cortex-A55 + 4×Cortex-A76）、Mali-G57 MC5（Panfrost）、FT3518 触控、Samsung S6E8FC01 面板、MT6359 主 PMIC、MT6315 副 PMIC、MT6360 充电/Type-C、内置 Wi-Fi（gen4m/WMT 路径）。
- 内核：Linux **7.3.8**。上游 tarball `linux-7.3.8.tar.xz` 的 SHA-256 为 `92e118f37ec9971bb20f91144cc5907fac4af7899f60109681ce2462e0e22eec`。
- 默认分支：**`mainline-7.3.8`**，仓库根目录就是可 `make` 的完整内核源码树。
- 远端：GitHub `atom-mt6873-linux-7.3`（`origin`，地址见 `git remote -v`）。

命名约定：本项目自行编写的文件、符号、compatible 与设备树宏使用 `mt6875`；直接复用的上游 mt6873 代码保持原名，不要只为统一名字批量重命名。

## 单一真源

修改前先认准以下位置，避免在多个副本间漂移（以下描述的是当前仓库布局）：

| 内容 | 当前维护位置 |
|---|---|
| SoC / 板级设备树 | `arch/arm64/boot/dts/mediatek/mt6875.dtsi`、`mt6875-atom-usb.dts` |
| 生产内核配置 | `arch/arm64/configs/atom_defconfig` |
| MediaTek 主线驱动补丁结果 | `drivers/`、`include/`、`sound/` 等 Linux 源码树 |
| 内建 Wi-Fi 源码 | `drivers/misc/mediatek/connectivity/`（含 `vendor/`、`shim/` 与构建 Makefile） |
| Wi-Fi 配置与探针 | `wifi/config-builtin.mk`、`wifi/config.mk`、`wifi/probe/`、`wifi/build/run_probe.sh` |
| 可选 PanVK v9 用户态源码与锁定输入 | `panvk-v9/`（`inputs/`、`inputs.lock.env`、`scripts/build-panvk-v9.sh`） |
| PanVK/发布辅助脚本 | `tools/panvk-v9/` |
| 音频测试辅助 | `tools/atom-audio-tone.c`、`tools/atom-audio-test.service` |
| 参考配置片段 | `configs/`（说明性质，**不替代** `atom_defconfig`；`atom-iommu-dma-debug.config` 默认仅用于诊断，不并入生产配置） |
| CI | `.github/workflows/atom-build.yml`、`.github/workflows/panvk-v9-userspace.yml` |
| 子系统状态与路线 | `docs/STATUS.md`、`wifi/README.md`、`panvk-v9/README.md` |
| 早期 bring-up 历史快照 | `docs/legacy/PATCH-STATUS.md`、`docs/legacy/CONFLICT-ANALYSIS.md`（只作追溯，非当前状态） |

`wifi/` 根目录保留构建配置、探针和报告；可编译的 vendor/adaptor/gen4m 源码树已经归并到 `drivers/misc/mediatek/connectivity/`。不要再从旧分支复制 `wifi/vendor/` 或 `wifi/shim/` 覆盖新树。

仓库**不包含**固件、NVRAM、Wi-Fi 校准数据、rootfs、镜像、`.ko` 预编译件或私有签名材料。运行时所需固件/NVRAM 由设备系统分区提供。

## 构建与验证

### 本地/CI 通用命令

依赖（Debian/Ubuntu 示例）：

```sh
sudo apt-get update
sudo apt-get install -y gcc-aarch64-linux-gnu bc bison flex \
  libssl-dev libelf-dev device-tree-compiler ccache
```

配置并构建：

```sh
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- atom_defconfig
make -j"$(nproc)" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
  CC="ccache aarch64-linux-gnu-gcc" HOSTCC="ccache gcc" \
  Image.gz mediatek/mt6875-atom-usb.dtb
```

主要产物：

- `arch/arm64/boot/Image.gz`
- `arch/arm64/boot/dts/mediatek/mt6875-atom-usb.dtb`
- `vmlinux`、`System.map`（用于内建符号检查）

注意：

- `CONFIG_CRASH_RESERVE` 是隐藏符号，由 `CONFIG_CRASH_DUMP=y` 选中；修改配置后检查 `.config` 时，应同时确认 `CONFIG_CRASH_DUMP=y` 与解析后的 `CONFIG_CRASH_RESERVE=y`。
- 当前默认配置采用 Wi-Fi 内建（`mtk_wcn_wlan_gen4_init`、`mtk_wcn_wmt_wifi_init` 等符号位于 `System.map`/`vmlinux`），不依赖外部 Wi-Fi `.ko` 或 `uname -r`/vermagic；这是当前已验证路线，不等于其他模块化/驱动路线在技术上不存在。替代路线可作为独立方案评估，但需写清版本耦合和验证边界，不要与当前默认配置混用。
- 当前内建方案及 iwd 的 AF_ALG 使用依赖 `CONFIG_CRYPTO_USER_API_*`、`KEY_DH_OPERATIONS` 等内建加密符号；改换加密/用户态路线时需重新核对这些依赖。
- 提交前清除构建产物（`.config`、`.o`、`.dtb`、`Image*`、`.ccache` 等）；这些不应入库。
- 本地缺少交叉工具链时，用 CI 的 `atom-build.yml` 验证，不把“未编译”写成“已通过”。执行环境没有 `make`/交叉编译器时尤其注意。

### CI (`atom-build.yml`)

- 触发：推送到 `mainline-7.3.8`、指向该分支的 PR、`workflow_dispatch`。
- 步骤：安装依赖与 `ccache` → 恢复 `.ccache` → `atom_defconfig` 与必需符号断言 → 构建 `Image.gz` + DTB → 编译静态 Wi-Fi 探针 → 内建符号/WEXT/built-in 检查 → 上传日志与产物。
- `ccache`：`CCACHE_MAXSIZE=500M`，缓存目录为工作区 `.ccache`；每个提交保存新的精确 key，并以当前 ref 与前缀恢复键复用。`CCACHE_COMPILERCHECK=content`。
- 产物命名：内核/探针仍为 `stage15-wifi-probe-<run_id>-<attempt>`；不要改这个名字，`tools/panvk-v9/assemble-release-bundle.sh` 与旧文档依赖它。
- `wpa_supplicant` 便携运行库下载步骤是可选的，失败不阻塞内核产物。
- `panvk-v9-userspace` 与 `release-bundle` 仅在手动 `workflow_dispatch` 时运行；日常 push/PR 只做内核与探针构建。
- `builtin-check` 至少检查：`System.map` 中 Wi-Fi 内建符号、`wext: drop cmd` 保护字符串、`built-in mode` 字符串、且生成树中不存在 `wmt_drv.ko`/`wmt_chrdev_wifi.ko`/`wlan_drv_gen4m.ko`。
- 构建通过只是编译/配置门，不等于实机验收；涉及寄存器、供电、时钟、复位顺序的改动应在目标设备或证据覆盖范围明确的等价环境上确认。

## 设备验证纪律

- 当前默认验证流程**只写 `recovery` 分区**，并回读哈希校验；默认保持原厂 `boot` 作为回滚基线，不改写分区表。其他启动/刷写路线（例如显式设计并验证的 boot/中间引导器方案）技术上也存在，但应作为单独方案，在设备所有者明确同意、做好备份/回滚并单独验证后再采用；本文件不把默认流程表述为唯一路线。
- 默认不由 Agent 自动重启或关机，由用户手动重启并进入测试系统；若采用其他自动化测试流程，应由设备所有者明确安排其节奏与回滚方式。
- 串口调试默认 **115200**（实际启动控制台参数以当前镜像/DTS 为准）；操作设备前先确认串口与 `adb` 状态。
- 测试不得抢用户前台窗口、不得自动弹窗或启动可见 GUI；需要 GUI 的验证由用户手动执行。命令行/日志/文件哈希/计数可后台完成。
- 任何刷写方案都应保留当前镜像备份；只写目标分区，写后回读校验。异常断电/重启后先查 `pstore`（`/sys/fs/pstore/console-ramoops-*`），不要未查证就归因于 GPU/CPU。
- 未核实的寄存器偏移、位定义、时钟、供电与延时不得盲写；必须先有厂商源码、主线同源驱动、DTS 或实机只读证据。不要通过伪造 compatible 让别的 SoC quirk 生效。
- 当前项目要求核心功能（CPU/GPU/音频/Wi-Fi 等）保持发行版无关：修复放在内核/标准接口/硬件协商层，不写死 Arch、Denial、PipeWire、WirePlumber 等发行版专有路径；非核心外设驱动可以按发行版打包。若评估发行版特定方案，应作为单独路线并明确偏离当前项目目标，不混入核心默认。

## 当前默认路线、实测边界与可选替代方案

### CPU 调频（当前默认路线与历史实测）

- 当前默认使用主线 CCF 路线：`clk-mt6875-mcucfg` + `drivers/cpufreq/mediatek-cpufreq.c` + 全 16 档真实 MT6875 OPP + MT6315 Vproc1/2 + MT6359 `vsram_proc1/2`。
- 当前默认 OPP 表来自这台测试设备的 Android `cpufreq_oppidx` 实测（电压 code×10µV）；其他设备/批次/固件应重新核对，不能默认完全相同：
  - A55：500–2000 MHz，600000–850000 µV（16 档）。
  - A76：774–2600 MHz，600000–893750 µV（16 档）。
- 当前树内默认配置的持续档为 **A55 1.625 GHz / A76 2.133 GHz**；自动 boost：Peak 5 s（A55 2.0 GHz / A76 2.6 GHz）→ Mid 30 s（A55 1.812 GHz / A76 2.266 GHz）→ 持续档；手动 boost 为 5 s Peak 单档。
- 以下长时测试记录仅基于**这台 atom 测试机**在当时的实测，可能受电池电量/健康状态、USB 供电/连接状态、充电状态、环境温度等未完全隔离的因素影响，不能视为 MT6875 平台或其他同型号设备的普适安全上限，也不代表其他机器会出现相同问题或能够稳定复现。
  - Stage39（A55 1.687 GHz 持续）约 783 s 后掉电；Stage40（A76 2.266 GHz 持续）约 287 s 后自动复位；Stage41（A76 4 核 2.433 GHz 单簇）约 218.5 s 后掉电。这些是该机当时单条件下的异常记录，不是对其他设备必然失效的结论。
- 因此，在该机尚未补充电池与 USB/供电条件的对照验证前，当前树内配置采用 A55 1.625 GHz / A76 2.133 GHz 的持续档与分级 boost 作为保守默认工作点（具体以当前 DTS/源码为准）；未经分条件验证，不建议直接上调默认持续档、改 OPP 电压或合并供电映射。
- 历史实测中 Stage42 自身**未跑 900 秒满载**；Stage38 的 900 秒满载通过是在这台机器当时条件下的实测结果。不要把历史实测套到其他配置或后续版本上，也不要写成“Stage42 900 秒已过”。
- 替代路线：旧的 MCUPM/CSRAM 路线资料、分支与文档仍保留，未来可能重开；其他基于同等硬件约束的 cpufreq 驱动、governor/boost 策略或不同 OPP/电压映射也可另行评估。当前 CCF 路线及上述分级 boost 配置是该阶段已验证的默认实现，不是唯一方案；后续合并或试验其他版本时以当前源码与实际验证记录为准，替代路线需单独完成供电、频率与稳定性验证。

### GPU / Panfrost

- 当前默认采用 Panfrost + 这台测试设备实测的 MT6315 `USID7 VBUCK1/Vgpu` 供电与八档 OPP（358–902 MHz / 562500–718750 µV）；其他供电实现或频点表应另行核对。
- 当前默认让 `mfg1` 正常关开；在这条路径上，`drivers/pmdomain/mediatek/mt6875-pm-domains.h` 中 `MFG1` 的四组 `bp_cfg` 总线保护（对应 `include/linux/soc/mediatek/infracfg.h` 的寄存器/掩码）是避免已知硬挂的关键修复，来自原厂同源序列。保留它是当前默认路线的要求；若尝试其他电源保持/管理路线（例如不同保持域、不同断电/上电序列或由其他组件接管），应在独立实验分支完整验证后再评估，未经测试不要直接删除、重排或跳过当前保护序列。
- 当前证据口径：Stage31 候选在干净 `auto` 下完成 440 s、128 次真实 devfreq 换频、八档覆盖且零 GPU 故障；但真实 `runtime suspend/resume` 仅覆盖启动期 5 对，长时间反复 suspend/resume 未充分验收，仍属**候选/部分验收**。其他路线若有独立完整证据，可按各自结果另行记录。
- 历史测试中同时硬开 `GPU_PM_RT` 与 `CLK_DIS` 出现过问题，因此当前默认避开该组合，并优先评估 `GPU_PM_RT | VREG_OFF` 等方案；这不是对所有时序组合的普适结论。VGPU/VSRAM 电压、PLL 延时、`PCW_CHG` 与复位超时在缺少硬件依据时不要盲改。
- `PCW_CHG`（bit31）是软件 strobe，不应单独当作“PLL 未锁定”证据。当前走 `mfg1` 正常关开的路线在关闭前应执行完整总线保护与上电恢复；若尝试 `mfg0`/`mfg2..mfg6` 或 `mfg1` 的替代电源策略，应单独验证。
- `docs/STATUS.md` 与 `panvk-v9/README.md` 记录 PanVK 为独立用户态 ICD 候选，当前不编入内核；其他用户态/ICD 集成方式也可评估，但不建议为了迁就用户态测试而改动默认内核电源策略。

### 音频

- 听筒/主扬声器两链路分离：MT6359 + AFE 是基础链路；主扬声器由 CS35L41（I2C6 `0x40`，Halo）驱动。当前验证以 **ASP** 通路为主，未采用旧 DSP 私有框架。
- 替代路线：DSP 保护/直通路线并非被排除，但需要匹配的固件、主线 `cs_dsp` 兼容驱动与独立验证；其他安全路由、校准或限幅实现也可作为候选。
- 当前内核按硬件格式/速率自动计算 SCLK，不在 PipeWire/WirePlumber 写死 `S16LE/48 kHz/2ch` 等格式；若采用固定格式或用户态 DSP 等替代方案，应限定适用范围并验证格式/速率，不把它当成核心默认。
- 当前增益上限通过 `platform_max` 夹位实现：Digital PCM ≤57（约 −9.5 dB；原始 SX 控值 741）、Analog ≤1（约 +1.5 dB）。其他硬件/固件/用户态限幅方案也可评估，但需实测验证不会削波或过载；当前 SX 控件路径上不要把 `snd_soc_limit_volume` 直接套用（会 `-EINVAL`）。
- 当前未搬运原厂 `audio_device` EQ/DRC 参数，因为没有可靠转换依据；若后续有参数解析或实测校准依据，可另行评估。
- 当前麦克风采集仍后置/未实现；codec 有 capture 能力本身不构成麦克风可用证据。

### Wi-Fi

- 当前默认实现：Linux 4.14.357 厂商 connectivity（WMT/adaptor/gen4m）+ 主线 7.3.8 shim，**编入 vmlinux**；不依赖外部模块、`uname -r` 或 vermagic。当前沿用设备原厂工作路径的 generic CONNAC2X 配置，`CONFIG_MTK_WIFI_CONNAC2X` 与 2x2 关闭；不要照搬 MT6789/MT6885/MT6893 的 conninfra/EMI 表。
- 替代路线：更新版本的厂商驱动/固件、其他上游 Linux WLAN 框架，或明确接受版本耦合且独立隔离的模块化打包方式，都可作为候选；当前配置只是这台设备上已验证的默认，不代表其他板卡/固件必须采用相同开关组合。
- 已验收：单 STA 的 2.4 GHz 与 5 GHz 关联、DHCP/DNS/NTP/HTTPS；已连接态直接切换 SSID、断开后重连、首次打开列表扫描。AP/热点、P2P、吞吐基准、长时压力与休眠唤醒未专项验收。
- 当前驱动栈的已验证修复：WEXT 丢弃已注销 netdevice 的事件，避免 systemd-resolved 的 `invalid ifindex 0` 断言；换用其他 WLAN 栈时，应由对应机制解决同类问题，不要求照搬该补丁。
- 可选 BT/GPS 组件未配置时返回 `-1` 并打印两行 `do common driver init failed, ret:-1` 属已知非阻塞日志；`authSendDeauthFrame: No unused DEAUTH_INFO_T !` 也只是限速池短暂用满的已知告警，不代表 WLAN 失败。
- 当前未启用 `CFG_SUPPORT_CONNAC2X`/2x2 时，不要把它当作简单“修配置”直接改为 1；若切换到其他配置/驱动路线，应作为独立实验重新验证 EMI 与固件路径。涉及固件 EMI 下载/偏移的内容需回到版本化源码与实机日志核对。

### 显示 / 触控 / 其他

- 当前触控默认使用 `edt-ft5x06`（无独立 FT3518 Kconfig）与显式 400 kHz I2C；在这条路径上，MT6875 通过软件写 `OFFSET_CLOCK_DIV` 修复（主线 `i2c-mt65xx` 兼容处理已在补丁中）。其他候选包括其他匹配的触控驱动/绑定、I2C 时钟树/频率的其他修法，以及 100 kHz 降速或其他分频作为诊断或临时方案；当前默认保留已验证的 400 kHz + 分频修复，替代方案需验证吞吐、丢帧与稳定性。
- 当前显示/背光走主线 Mediatek DRM + Samsung S6E8FC01 面板，不使用强制最大亮度的诊断补丁；其他面板驱动/背光策略如有独立验证也可评估。
- 当前设备树采用原生独立 MT6875 DTS（不 include MT8192），复用上游驱动时按其 match 名绑定（如 `mediatek,mt6873-pinctrl`）；这是当前结构选择，其他经核实且不依赖伪造 compatible 的绑定/复用方式也可评估。

## 当前未完成与表述边界

以下仅是当前仓库的进度与现有证据范围，不代表不存在其他实现路线。

- 麦克风采集：仅完成只读可行性评估，采集 DRI/前端与 DTS 修改未实施。
- 蓝牙、GPS、摄像头、基带/蜂窝：未移植或未启用。
- Wi-Fi 的 AP/热点、P2P、吞吐/长时压力/休眠唤醒：未验收。
- GPU 长时间重复 runtime suspend/resume 与多轮压力：仍未最终验收（Stage31 仅正向初筛/部分证据）。
- CPU 结温热保护、CCI DVFS、冷启动复测、1A 输入限流对照：均已随当前阶段收尾暂停；未验证前不要声称支持。
- 历史上 Stage42 未单独跑 900 s 满载；不要据历史结果外推更高持续频率或电压在其他设备/条件下的表现，也不要把历史阶段名当作永久“最新版”。
- CI 的 `Image.gz` + DTB 只是内核构建产物，不是可直接刷入的 recovery；recovery/rootfs 需要额外 initramfs、AVB/模板和用户态环境，且这些私有材料不入库。

## 改动流程与提交要求

1. 先读本文件、`docs/STATUS.md` 与相关子目录 README；需要历史时查旧分支/tag，不改写历史。
2. 做最小完整改动，优先保留当前默认路线已验证的修复；不顺手重构 vendor 代码、不批量重命名 mt6873、不删除旧 CPU/GPU 路线材料。替代路线可在独立实验分支试验，验证成熟后再决定是否迁移，勿混入默认分支。
3. 每处改动说明“为什么”和影响范围；修改驱动时同步评估 DTS/config/文档/CI。不要引入警告或新 Kconfig 依赖而不更新 `atom_defconfig`/CI 断言。
4. 本地至少做静态校验：`git diff --check`、相关 C 文件语法/编译（条件允许）、YAML 解析、配置符号检查、确认无构建产物入库。无法编译时明确说明以 CI 为准。
5. 提交信息用清晰英文短标题（可用 `subsystem: summary`），正文写实测/验证限制。**已推送历史禁止 force-push、rebase 改写或删除分支/tag。** 若需修正，追加新提交。
6. 不自动执行 `git push`/刷机/重启等有外部副作用的动作，除非当前任务明确要求并由用户确认；未经明确授权不得删除旧分支、历史 tag 或旧文档。
7. 对外文档用中性技术口吻：说明适用设备/条件、步骤、校验、限制；不要写个人身份信息、私有路径、聊天截图、账号/令牌或“作者设备”叙事。
8. 上游 `.gitignore` 在 Windows `core.ignorecase=true` 下会把 `*.S` 当成 `*.s`，并忽略点目录与 `*.patch`；新增 `*.S`、`.github/` 文件或 `panvk-v9/inputs/*.patch` 时用 `git add -f`，并检查 `git status --ignored` 是否还有源码漏网。

## 历史与分支模型

- `mainline-7.3.8`：默认完整源码分支（根 `Makefile`、`Kbuild`、全树源码、集成补丁结果、CI）。
- `main`、`stage*`、`archive/*`：历史开发/验收分支，保留用于对比与回退；不要删除或重写。
- 现有 4 个验收 tag：`stage18-wifi-accepted`、`stage19-gpu-accepted`、`stage20-gpu-runtime-pm-accepted`、`stage21b-gpu-dvfs-accepted`，全部原样保留。
- 旧分支的 `patches/`、`dts/`、`wifi/vendor`、`wifi/shim`、`wifi/build/intree` 不复制到新树；其内容已换算为 `mainline-7.3.8` 的普通 git 提交。需要追溯时查旧分支或 git 历史，不要把旧补丁再应用一遍。
