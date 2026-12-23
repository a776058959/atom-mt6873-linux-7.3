# atom-mt6873-linux-7.3

Redmi 10X 5G（代号 atom，天玑 820 / MT6873，软件标识 MT6875）主线 Linux **7.3.8** 移植工作区。

上一代 6.18.59 的移植记录在 [atom-mt6873-mainline-linux](https://github.com/a776058959/atom-mt6873-mainline-linux)。

## 当前状态（2026-12-23）

**验收基线：`stage21b-gpu-dvfs-accepted` 标签指向 `e9bf60cba9a4ad54b0fab36becd5edd5bddf27a9`（Stage21b GPU 八档 OPP/DVFS + MFG mux 改频 parking notifier 最低证据通过；构建在 Stage20 runtime autosuspend、Stage19 真实 VGPU 供电/单点 OPP 与 Stage18 内建 Wi‑Fi 之上；`stage20-gpu-runtime-pm-accepted`、`stage19-gpu-accepted`、`stage18-wifi-accepted` 保留作回退验收基线）。**
Stage21b 对应内核 CI run `51240608099`（`success`、`builtin-check PASS`）、recovery SHA-256 `a7f6d808a9c9931e9580cd8dd4347b3d85fb1f517773098e01fb28d7ac0f8eee`（仅写 recovery，boot 仍 `b600ed30…a1c4c` 未改写）。用户手动启动（Linux `7.3.8-g278d71d7805a-dirty`）实测两轮「静止 20 多秒后再滑动、点击」均无死机/卡死（未快速点屏、未息屏锁屏）。回 Android 后只读回收 linuxdata persistent journal（约 203.9 s，正常关机）：`fast_rate=902000000 Hz`、`runtime PM autosuspend enabled`；**128 次 devfreq transition 编号 1..128 连续、全部 old!=new**（升 45/降 83），八档全部真实出现（含 902 MHz×45、855 MHz×13），硬件频率与 VGPU 回读均匹配 OPP 表；47.067 s 无 transition 后 #84 直接 358→902 MHz 成功；**全程零 GPU fault/AS_ACTIVE/timeout/reset/页错误/devfreq set_rate 错误/Oops/panic/WARNING**（仅一条无关 EXT4 小写 warning）。限制：128 条打印上限在 12:32:45 用完，之后无 transition 行（第二轮无法从被截断计数独立辨认）；runtime suspend/resume 只打印前 5 对且都在开机早期，后续静止是否实际挂起无日志确认；未直接观测 26 MHz mux 寄存器；未测快速连点、锁屏/息屏亮屏、长时间压力与完整 6–10 循环。**只算最低证据通过（部分实机验收）**，证据 `wifi-port/reports/run-20261223-stage21b-verify-raw/` 与 `wifi-port/reports/stage21b-gpu-dvfs-parking.md` 第 8 节。
Stage20 对应内核 CI run `51122099162`（`success`、`builtin-check PASS`）、recovery SHA-256 `32be6e7ec2d26be2bf1a42e9e381b46c12ff860f79da406bc93e46c73aa2afc7`；用户手动启动后实测 **5 对 runtime suspend/resume、全程零 GPU fault/reset/Oops**，Wi‑Fi 内建 probe 成功。**限制**：用户 6–10 个 idle→wake 循环被 Denial 锁屏打断、未走完；计数器只打印前 5 次；亮屏瞬间的白斜纹闪帧根因未定位（独立于 GPU runtime PM 的显示 DPMS wake 问题）。设备 `boot` 分区始终未改写。

| 子系统 | 状态 | 说明 |
|---|---|---|
| 启动 / 显示 | 可用 | 主线 7.3.8 启动进桌面；显示与背光工作 |
| 触控 | 可用 | FT3518 主线驱动；修复 MT6875 I2C 时钟分频后稳定约 180 Hz 上报 |
| GPU | **最低证据通过（真实供电 + runtime autosuspend + 八档动态 DVFS/OPP）** | Panfrost 硬件加速（Mali‑G57 MC5，5 核）；真实 MT6315 VBUCK1/Vgpu 供电；Stage21b 启用 MT6875T 原厂八档 OPP（358–902 MHz / 562500–718750 uV）+ MFG mux 改频 parking notifier（0136）；实机 journal 证实 128 次真实换频、八档全部出现、硬件/VGPU 回读匹配、全程零 GPU fault/reset；用户两轮静止 20+s 后滑动/点击无卡死。限制：打印上限后第二轮不可见、只打印前 5 对 runtime PM、未测快速点击/锁屏息屏亮屏/长时压力；亮屏白斜纹闪帧为独立显示问题待查 |
| 音频输出 | 可用 | MT6359 + CS35L41；内核按格式/速率自动计算 SCLK，PipeWire/Denial 中音乐播放实机可闻 |
| 音频输入（麦克风） | 暂缓 | 只完成只读可行性评估，采集驱动尚未实施 |
| Wi‑Fi | **已验收** | WMT / WLAN adaptor / gen4m 内建进 vmlinux，不依赖 `.ko` 或内核版本号；2.4 GHz / 5 GHz STA 连接、已连接态直接切换 SSID、断开后重连、开机首次扫描均通过 |
| Bluetooth / GPS | 未启用 | 当前构建未启用 BT/GPS，不影响 WLAN |

Wi‑Fi 细节、验收日志口径与已知限制见 [wifi/README.md](wifi/README.md)；
更完整的子系统状态、可选项与后续路线见 [docs/STATUS.md](docs/STATUS.md)。

## 已知边界（当前不等于最终完成）

- 麦克风采集按用户要求继续后置。
- GPU 供电与单点 OPP 已验收；Stage20 runtime suspend/resume 与 Stage21b 八档动态 OPP/DVFS（含 parking notifier）均只算最低证据通过/部分验收：Stage21b 实测两轮静止 20+s 后滑动点击正常、日志 128 次真实换频八档全覆盖且零 GPU fault/reset，但打印上限后的活动、每次静止的实际挂起、快速连点、锁屏/息屏亮屏与长时压力未验收；亮屏白斜纹闪帧为未定位的独立显示 DPMS wake 问题。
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
