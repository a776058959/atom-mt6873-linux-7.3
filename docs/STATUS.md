# MT6875 主线 Linux 7.3.8 项目状态与路线图

状态日期：2026-12-23

## 验收基线

- 仓库：`a776058959/atom-mt6873-linux-7.3`
- 当前验收代码提交：`29176532339c8fd172d79bded58d3f3427901032`（分支 `stage19-gpu-vgpu-opp`，tag `stage19-gpu-accepted`；Stage19 GPU 供电/单点 OPP，构建在 Stage18 内建 Wi‑Fi 基线 `31d45a8d0447ee8145463a515c9e3950cc912d64` 之上；`stage18-wifi-accepted` 标签保留）。
- Stage19 验收 CI：run `51113413728`（`success`，`builtin-check.txt` PASS，0 error；`stage15-vmlinux.log` 757 warning、`stage15-image.log` 632 warning 与 Stage18 基线一致）。
- Stage19 实机 recovery SHA-256：`e50d47ee67f2968181e4657d2caf971df51f6ab9283966fc49bda0d9b3b5343d`；仅写入 `recovery` 并回读一致，`boot` 始终未改写。2026-12-23 01:10–01:12 用户手动启动验收通过（显示、触控、GPU 动画正常，Wi‑Fi 可用），证据 `wifi-port/reports/run-20261223-stage19-gpu-vgpu-opp-raw/`。
- 上一基线 Stage18：`31d45a8d`（tag `stage18-wifi-accepted`，CI `51103337155`，recovery `a6ac2f09…fa1c2`）；2026-12-17 的 Stage11/12 原始归档仍保存在分支 `archive/gpu-stage11-stage12-candidate`（旧 main `ba12f388af6330543d50b7d9df379698578b85ab`）。

## 已验证能力

| 能力 | 当前状态 | 备注 |
|---|---|---|
| 主线启动 / Denial 桌面 | 已验收 | Linux 7.3.8；能进桌面并正常使用 |
| 显示 / 背光 | 已验收 | 面板与显示链路可用；GPU bring-up 期间保持 DIS 域正常 |
| 触控 | 已验收 | FT3518；400 kHz I2C 修复后稳定约 180 Hz |
| GPU 渲染 | **已验收（真实供电 + 单点 OPP）** | Panfrost，Mali‑G57 MC5（5 核，`shader_present=0x50045`）；真实 MT6315 VBUCK1/Vgpu 供电、单点 OPP 358 MHz / 562500 uV；runtime 仍强制 active，待机省电未实现 |
| 音频输出 | 已验收 | MT6359 + CS35L41；内核自动计算 SCLK/格式；PipeWire 下播放实机可闻 |
| 麦克风采集 | 暂缓 | 只读可行性评估完成，采集驱动与 DTS/机器驱动修改尚未实施 |
| Wi‑Fi | **已验收并内建** | 2.4 GHz / 5 GHz STA、直接切换 SSID、断开后重连、首次扫描列表均通过；不依赖 `.ko` / 内核版本号 |
| systemd-resolved | 已验收 | WEXT 修复后启动无 `invalid ifindex 0` 断言/重启 |
| Bluetooth / GPS | 未启用 | 未移植，不影响当前 WLAN；会产生可选组件 `ret:-1` 日志 |

详细的 Wi‑Fi 来源、配置、已验证项与告警见 [../wifi/README.md](../wifi/README.md)。

## 后续路线一：GPU 供电与省电

当前基线（Stage19，`2917653`）：DTS 已移除 `atom_vgpu_on` 固定 800 mV 代理，`MFG0` 域与 Panfrost `mali-supply` 改用真实 MT6315 `USID7 VBUCK1/Vgpu`，GPU 只有单点 OPP `358 MHz / 562500 uV`；Panfrost 补丁 `0107` 仍在 probe 中 `pm_runtime_forbid()` 强制 runtime-active，因此**尚未进入省电状态**。

### 阶段 1：真实 MT6315 VGPU 供电与单点 OPP（2026-12-23 实机验收通过）

分支 `stage19-gpu-vgpu-opp` 将归档 Stage11 的 `eb06c3d`、`8d5352a` 重放到 Stage18 基线上，合并为提交 `29176532`：

- `eb06c3d`：新增 `patches/0111-spmi-mediatek-extend-wfvldclr-timeout.patch`，把 SPMI PMIF 冷启动 `WFVLDCLR` 等待从正常命令超时放宽到 50 ms（公开上游同类修复）；此前 Stage8A 记录到 `failed to wait for SWINF_WFVLDCLR` 导致 MT6315 `Vgpu` 读电压 `-ETIMEDOUT`、probe `-110`。
- `8d5352a`：DTS 使用真实 `mediatek,mt6873-spmi` + `mt6315_7` 的 USID7 `VBUCK1`/`Vgpu`（300000–1193750 uV），MFG0 domain-supply 与 Panfrost `mali-supply` 改接该 regulator；GPU 单点 OPP `358 MHz / 562500 uV`，保留 DIS 电源域与 MFG0 `mfg` clock。

验收结果（2026-12-23 01:10:32 启动，01:12:24 正常关机回 Android）：内核 `7.3.8-gd764c0a58cb7-dirty`；日志无 `SWINF_WFVLDCLR`/`ETIMEDOUT`/probe 失败，Panfrost probe 成功（`mali-g57 id 0x9093`、`shader_present=0x50045`、`clock rate = 357999878 Hz`），硬件 GLES 渲染正常；`gpu sched timeout`、`AS_ACTIVE`、`wait_ready fail`、`reset failed`、`Oops`、`panic`、`WARNING` 均 0 命中；内建 Wi‑Fi `common driver init finish:0`/`wlanProbe: probe success`、触控、音频正常。限制：MT6315 驱动成功时不打印 probe 行，`562500 uV` 为 DTB OPP 配置值，尚未抓取运行中电压/OPP 遥测。详见 `wifi-port/reports/stage19-gpu-vgpu-opp.md` 第 7 节。

### 阶段 2：真正的 GPU runtime suspend/resume（当前最大省电缺口）

- 硬件口径：本机为 **MT6875（天玑820），Mali‑G57 MC5（5 个 shader core）**；MT6873（天玑800）是 MC4，不作 GPU 参考；**MT8192 同为 MC5，是主要参考**。本机 GPU 用 `MFG2..MFG6` 五个 core 域（`core0..core4`）。
- 归档 Stage12 `ba12f38`（补丁 `0112-panfrost-keep-non-rt-active.patch`）只是把 Stage8B 强制 active 改成“平台缺少 `GPU_PM_RT` 才 `pm_runtime_forbid`”；MT6875 当前 `pm_features` 仅 `GPU_PM_CLK_DIS | GPU_PM_VREG_OFF`，故该补丁仍保持 runtime-active，不省电。MT8192 同样不含 `GPU_PM_RT`，其通用路径依靠 GPU 自身 core power off + genpd 关 MFG2–6 域，resume 走 soft reset/power on/MMU/JM reset；本机只有一个 `CLK_MFG_BG3D` 时钟、无 bus/bus_ace 时钟，不宜盲开 `GPU_PM_RT`。
- 下一步（Stage20 `stage20-gpu-runtime-pm`）：移除 probe 的无条件 `pm_runtime_forbid()`，允许 50 ms autosuspend，加临时 suspend/resume 计数日志与 `trace_armed`，重复 idle→autosuspend→wake（≥5 次）验证显示/渲染正常且无 timeout/fault/reset；通过后再清理诊断并合入。失败则回退 Stage19 recovery 并针对 MFG 域状态/reset/regulator 补诊断。

### 阶段 3：多档 DVFS/OPP（性能与负载下省电）

- 目前只有 bootloader 选定的 358 MHz 单一频点；在 Stage20 runtime PM 稳定后，参考 MT8192 MC5 的 `gpu_opp_table`/devfreq 结构，但频点/电压数值取 MT6875 自己的原厂数据，先验证 MFG PLL（`mfgpll`→`mfg_pll_sel`→`CLK_MFG_BG3D`）`clk_set_rate` 真能改频并回读，再补多档 OPP/governor，验证负载下动态调频调压、热稳定与 UI/游戏流畅度。
- CPU 调频是另一条平台级难题（受 bootloader/secure world 固定），不属于本条 GPU 路线。

## 后续路线二：Wi‑Fi 非阻塞尾巴

核心联网、切换、重连、首次扫描均已验收。以下均为可选加固/清理：

1. **deauth 限速告警**：`authSendDeauthFrame: No unused DEAUTH_INFO_T !` 是固定大小的 DEAUTH_INFO 限速池暂时用满；deauth 仍正常发送并回调完成，未影响断开/切换。若要清理，需要研究扩大池或更平滑的限速策略，确保不放开 deauth 洪泛；低优先级。
2. **BT/GPS 可选组件日志**：未启用 BT/GPS 时 `do_connectivity_driver_init(49/53)` 打印 `do common driver init failed, ret:-1`（实际来自未配置的 BT/GPS 弱返回，随后 WLAN 成功）。可改为在日志里区分“未配置跳过”与真实失败；若要真正支持蓝牙/GPS，则是独立子系统移植（传输、固件、协议栈/定位），不属于 Wi‑Fi 修复。
3. **vendor 历史编译告警**：内建编译日志仍有既有厂商移植告警（与引入前基线数量/类别一致，改动行无新增）；可分批清理但无功能收益，不建议优先做。
4. **功能外延未验收**：当前只启用并验收单 STA；AP/热点、P2P/直连、吞吐基准、长时间压力、休眠唤醒未测。连接态新出现 AP 仍可能要手动刷新列表（用户接受；首次打开列表已由初始扫描服务覆盖）。
5. **CI 工作流命名/触发整理**：`.github/workflows/stage15-wifi.yml`（显示名 `MT6875 7.3.8 kernel + built-in Wi-Fi`）是当前有效验收入口，但只对旧分支 `stage15-wifi-port` 自动触发，需在 `main` 上手动 `workflow_dispatch`；旧 `build.yml` 仍是 2026-12-15 的 32 补丁阶段探针，却在 `main` push 时触发。后续可把旧工作流归档/改名并让新工作流覆盖 `main`，属于 CI 体验清理，不影响已验收内核。
6. **发行版适配**：内核/驱动修复与发行版无关；Arch/Denial 之外的发行版只需使用各自的 iwd、systemd-resolved、Wi‑Fi 固件/NVRAM 路径与 systemd 管理方式，初始扫描 glue 在没有 `iwctl` 时会安全跳过。

## 暂缓项

- **麦克风采集（Stage16）**：按用户要求继续后置。现有只读可行性报告建议的最小路径为：机器驱动增加 `Capture_1` 前端（UL1 + 复用 Primary Codec BE）、DTS `audio-codec` 配置 DCC mic-type，再用裸 ALSA 验证 48 kHz/S16_LE 采集；尚未实施。

## 提交文档说明

- [PATCH-STATUS.md](PATCH-STATUS.md)、[CONFLICT-ANALYSIS.md](CONFLICT-ANALYSIS.md) 是 2026-12-15 早期 bring-up 的历史快照，数字/结论不代表当前 `main`。
