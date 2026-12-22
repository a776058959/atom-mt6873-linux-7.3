# atom-mt6873-linux-7.3

Redmi 10X 5G（代号 atom，天玑 820 / MT6873，软件标识 MT6875）主线 Linux **7.3.8** 移植工作区。

上一代 6.18.59 的移植记录在 [atom-mt6873-mainline-linux](https://github.com/a776058959/atom-mt6873-mainline-linux)。

## 当前状态（2026-12-23）

**验收基线：`stage20-gpu-runtime-pm-accepted` 标签指向 `67ea124c2655894b8bb92beb561a286f9724852b`（Stage20 Panfrost runtime autosuspend 最低证据通过，代码构建在 Stage19 GPU 供电/OPP 验收 `2917653` 与 Stage18 内建 Wi‑Fi 基线 `31d45a8d` 之上；`stage19-gpu-accepted` 保留作回退验收基线，`stage18-wifi-accepted` 保留）。**
Stage20 对应内核 CI run `51122099162`（`success`、`builtin-check PASS`）、recovery SHA-256 `32be6e7ec2d26be2bf1a42e9e381b46c12ff860f79da406bc93e46c73aa2afc7`；用户手动启动后实测 **5 对 runtime suspend/resume、全程零 GPU fault/reset/Oops**，Wi‑Fi 内建 probe 成功。**限制**：用户 6–10 个 idle→wake 循环被 Denial 锁屏打断、未走完；计数器只打印前 5 次；亮屏瞬间的白斜纹闪帧根因未定位（独立于 GPU runtime PM 的显示 DPMS wake 问题）。设备 `boot` 分区始终未改写。

| 子系统 | 状态 | 说明 |
|---|---|---|
| 启动 / 显示 | 可用 | 主线 7.3.8 启动进桌面；显示与背光工作 |
| 触控 | 可用 | FT3518 主线驱动；修复 MT6875 I2C 时钟分频后稳定约 180 Hz 上报 |
| GPU | **最低证据通过（真实供电 + runtime autosuspend）** | Panfrost 硬件加速（Mali‑G57 MC5，5 核）；真实 MT6315 VBUCK1/Vgpu 供电 + 358 MHz / 562500 uV 单点 OPP 已实机验收；Stage20 启用 runtime autosuspend，实测 5 对 suspend/resume、零 GPU fault/reset/Oops（6–10 循环未走完，亮屏白斜纹闪帧待单独查；多档 OPP/DVFS 待做） |
| 音频输出 | 可用 | MT6359 + CS35L41；内核按格式/速率自动计算 SCLK，PipeWire/Denial 中音乐播放实机可闻 |
| 音频输入（麦克风） | 暂缓 | 只完成只读可行性评估，采集驱动尚未实施 |
| Wi‑Fi | **已验收** | WMT / WLAN adaptor / gen4m 内建进 vmlinux，不依赖 `.ko` 或内核版本号；2.4 GHz / 5 GHz STA 连接、已连接态直接切换 SSID、断开后重连、开机首次扫描均通过 |
| Bluetooth / GPS | 未启用 | 当前构建未启用 BT/GPS，不影响 WLAN |

Wi‑Fi 细节、验收日志口径与已知限制见 [wifi/README.md](wifi/README.md)；
更完整的子系统状态、可选项与后续路线见 [docs/STATUS.md](docs/STATUS.md)。

## 已知边界（当前不等于最终完成）

- 麦克风采集按用户要求继续后置。
- GPU 供电与单点 OPP 已验收；runtime suspend/resume 仅最低证据通过（5 对实测、零 GPU fault，6–10 循环未完成）；亮屏白斜纹闪帧为未定位的独立显示 DPMS wake 问题；多档 OPP/DVFS 尚未实现与验收（Stage21）。
- CPU 调频未实现，频率由 bootloader / secure world 固定；无效 cpufreq 路径曾导致卡死，不作为当前稳定基线的一部分。
- BT/GPS、热点/AP/P2P、Wi‑Fi 长时间压测与休眠唤醒不在已验收范围。

## 目录

```
patches/    主线 7.3.8 补丁队列（按文件名顺序应用）
dts/        mt6875.dtsi、mt6875-atom-usb.dts 等设备树
configs/    内核配置片段
tools/      辅助工具源码
wifi/       内建 Wi‑Fi 源码、配置与说明（见 wifi/README.md）
docs/       当前状态、路线图与早期 bring-up 历史文档
.github/workflows/
            stage15-wifi.yml：当前内核 + 内建 Wi‑Fi 的验收构建工作流
            build.yml：早期 32 补丁阶段的编译探针（历史，触发条件尚未同步）
```

## 构建与验证

- **当前有效构建**：GitHub Actions 工作流 **`MT6875 7.3.8 kernel + built-in Wi‑Fi`**（`.github/workflows/stage15-wifi.yml`），在 `main` 上通过 `workflow_dispatch` 手动触发，或按文件内分支触发规则执行。产物包含 `Image.gz`、`mt6875-atom-usb.dtb` 及 `builtin-check.txt`。
- 该工作流会下载并校验 Linux 7.3.8、应用补丁队列、安装 `dts/`、合并驱动配置，并使用 `wifi/config-builtin.mk` 将 Wi‑Fi 组件内建进内核；旧版 `build.yml` 仍触发于 `main` push，但其步骤早于当前补丁/配置/内建 Wi‑Fi 状态，不能作为验收依据。
- 本次验收的 recovery 由 CI 产出的 `Image.gz` 与同一 DTB/initramfs 打包，仅写入 `recovery` 分区并通过回读哈希确认；未写入 `boot`。

## 文档

- [docs/STATUS.md](docs/STATUS.md)：**当前**验收状态、GPU 供电/省电路线图、Wi‑Fi 非阻塞尾巴与仓库 CI 待办
- [wifi/README.md](wifi/README.md)：内建 Wi‑Fi 的来源、配置、已验证功能与已知限制
- [docs/PATCH-STATUS.md](docs/PATCH-STATUS.md)、[docs/CONFLICT-ANALYSIS.md](docs/CONFLICT-ANALYSIS.md)：**2026-12-15 早期 bring-up 历史快照**，仅作追溯
