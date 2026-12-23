# MT6875 主线 Linux 7.3.8 项目状态与路线图

状态日期：2026-12-23

## 验收基线

- 仓库：`a776058959/atom-mt6873-linux-7.3`
- 当前验收代码提交：`e9bf60cba9a4ad54b0fab36becd5edd5bddf27a9`（分支 `stage21b-gpu-dvfs-parking`，tag `stage21b-gpu-dvfs-accepted`；Stage21b GPU 八档 OPP/DVFS + MFG mux 改频 parking notifier **最低证据通过（部分实机验收）**，构建在 Stage20 runtime autosuspend `67ea124`、Stage19 真实 VGPU 供电/单点 OPP `2917653` 与 Stage18 内建 Wi‑Fi `31d45a8d` 之上；`stage20-gpu-runtime-pm-accepted`、`stage19-gpu-accepted`、`stage18-wifi-accepted` 保留作回退验收基线）。
- Stage21b CI：run `51240608099`（`success`，`builtin-check PASS`，0 error，warning 与基线一致）；recovery SHA-256 `a7f6d808a9c9931e9580cd8dd4347b3d85fb1f517773098e01fb28d7ac0f8eee` 仅写 recovery 并回读一致，boot 仍 `b600ed30…a1c4c`。
- Stage21b 实机（2026-12-23，Linux `7.3.8-g278d71d7805a-dirty`）：用户手动启动两轮「静止 20 多秒后滑动、点击」均无死机/卡死（未快速点屏、未息屏锁屏）。回 Android 后从 linuxdata 只读导出 persistent journal（12:31:28.650–12:34:52.505 +08:00，约 203.9 s，末尾 systemd 正常 Power Off）：`devfreq simple_ondemand ready: fast_rate=902000000 Hz, initial=358000000 Hz`、`runtime PM autosuspend enabled`；128 条 `devfreq transition` 编号 1..128 连续且**全部 old!=new**（升 45/降 83），八档全部真实出现（new 计数：358×16、440×19、523×6、605×8、688×11、772×10、855×13、902×45），硬件/VGPU 回读与 OPP 表一致（最高 902→901999573 Hz/718750 uV）；12:31:47.109→12:32:34.175 有 47.067 s 无 transition，之后 #84 直接 358→902 MHz 成功，持续到 #128（12:32:45.155）。全 boot GPU fault（wait_ready fail/AS_ACTIVE stuck/gpu sched timeout/soft reset timeout/Unhandled Page fault/devfreq set_rate/reset failed/Oops/panic/WARNING:/Tainted）0；仅一条无关的小写 EXT4 existing-errors warning。证据 `wifi-port/reports/run-20261223-stage21b-verify-raw/`、`wifi-port/reports/stage21b-gpu-dvfs-parking.md` 第 8 节。
- **Stage21b 限制（必须保留）**：① 0113 的 128 条打印上限在 12:32:45 用完，此后无 transition 行，用户所述第二轮无法从被截断的计数独立辨认；② runtime suspend/resume 仅前 5 对日志且都在开机早期，后续每次静止 20 s 是否真正挂起无日志确认；③ 0136 无 mux 寄存器日志，未直接观测 26 MHz parking，也未证明根因唯一性；④ 未测快速连点、锁屏上滑/息屏亮屏、长时间高负载/压力与完整 6–10 轮；只算最低证据通过，不等同完整验收。Stage21 失败候选 `df4c39a` 未合入，记录保留于 `wifi-port/reports/stage21-gpu-dvfs.md`。
- Stage20 验收 CI：run `51122099162`（`success`，`builtin-check.txt` PASS，0 error；`stage15-vmlinux.log` 757 warning、`stage15-image.log` 632 warning 与 Stage19 基线一致）；产物 `Image.gz` SHA-256 `4f345773…4156d`，recovery SHA-256 `32be6e7ec2d26be2bf1a42e9e381b46c12ff860f79da406bc93e46c73aa2afc7`。
- Stage20 实机：仅写入 `recovery` 并回读一致，`boot` 始终未改写（`b600ed30…a1c4c`）。2026-12-23 01:55:28–02:00:46 用户手动启动（Linux `7.3.8-gd4d8e5028709-dirty`）：`runtime PM autosuspend enabled`，`runtime suspend #1..#5` / `runtime resume #1..#5` 成对成功（clock 357999878 Hz，首次挂起在开机空闲约 4.08 s），全日志 `gpu sched timeout`/`AS_ACTIVE`/`wait_ready fail`/`reset failed`/`Oops`/`panic`/`WARNING:`/`Tainted` 均 0；内建 Wi‑Fi `common driver init finish:0` 与 `wlanProbe: probe success` 正常。证据 `wifi-port/reports/run-20261223-stage20-gpu-runtime-pm-lock-raw/`（`verification.txt` 与 `SHA256SUMS`），主报告 `wifi-port/reports/stage20-gpu-runtime-pm.md` 第 7 节。
- **Stage20 限制（必须保留）**：① 用户 6–10 个 idle→wake 循环被 Denial 锁屏打断，未走完；01:56:39 黑屏经日志判定为 Denial shell 主动锁屏并关 DPMS，不是 GPU 挂死；② 计数器只打印前 5 次，20 s 静止后是否每次真正挂起无法确认；③ 按电源键亮屏瞬间的白斜纹闪帧根因未定位，属独立显示 DPMS wake 问题，未在 Stage20 修改。只算最低证据通过，不等同完整循环验收。
- 回退基线：最近为 Stage20（`67ea124`，tag `stage20-gpu-runtime-pm-accepted`，recovery `32be6e7e…afc7`，单点 358 MHz/562500 uV + runtime autosuspend）；更早 Stage19 `2917653`（tag `stage19-gpu-accepted`，CI `51113413728`，recovery `e50d47ee67f2968181e4657d2caf971df51f6ab9283966fc49bda0d9b3b5343d`）；Stage18 `31d45a8d`（tag `stage18-wifi-accepted`，CI `51103337155`）。Stage11/12 原始归档仍在分支 `archive/gpu-stage11-stage12-candidate`（旧 main `ba12f388af6330543d50b7d9df379698578b85ab`）。

## 已验证能力

| 能力 | 当前状态 | 备注 |
|---|---|---|
| 主线启动 / Denial 桌面 | 已验收 | Linux 7.3.8；能进桌面并正常使用 |
| 显示 / 背光 | 已验收 | 面板与显示链路可用；GPU bring-up 期间保持 DIS 域正常 |
| 触控 | 已验收 | FT3518；400 kHz I2C 修复后稳定约 180 Hz |
| GPU 渲染 | **最低证据通过（真实供电 + runtime autosuspend + 八档动态 DVFS/OPP）** | Panfrost，Mali‑G57 MC5（5 核，`shader_present=0x50045`）；真实 MT6315 VBUCK1/Vgpu 供电；Stage20 实测 5 对 runtime suspend/resume；Stage21b 启用原厂八档 OPP（358–902 MHz / 562500–718750 uV）+ MFG mux parking notifier（0136）；实机 journal 128 次真实换频、八档全部出现、硬件/VGPU 回读匹配、零 GPU fault/reset；用户两轮静止 20+s 后滑动点击无卡死，正常关机。仅部分验收：打印上限后第二 loop 不可独立辨认、仅前 5 对 runtime PM 日志、未测快速连点/锁屏息屏亮屏/长时压力；亮屏白斜纹闪帧为独立显示问题待查 |
| 音频输出 | 已验收 | MT6359 + CS35L41；内核自动计算 SCLK/格式；PipeWire 下播放实机可闻 |
| 麦克风采集 | 暂缓 | 只读可行性评估完成，采集驱动与 DTS/机器驱动修改尚未实施 |
| Wi‑Fi | **已验收并内建** | 2.4 GHz / 5 GHz STA、直接切换 SSID、断开后重连、首次扫描列表均通过；不依赖 `.ko` / 内核版本号 |
| systemd-resolved | 已验收 | WEXT 修复后启动无 `invalid ifindex 0` 断言/重启 |
| Bluetooth / GPS | 未启用 | 未移植，不影响当前 WLAN；会产生可选组件 `ret:-1` 日志 |

详细的 Wi‑Fi 来源、配置、已验证项与告警见 [../wifi/README.md](../wifi/README.md)。

## 后续路线一：GPU 供电与省电

当前基线（Stage21b，`e9bf60c`）：在 Stage20 真实 MT6315 `USID7 VBUCK1/Vgpu`、runtime autosuspend（`GPU_PM_CLK_DIS | GPU_PM_VREG_OFF`、不启用 `GPU_PM_RT`）之上，DTS 将 `atom_gpu_opp_table` 扩为 MT6875T 原厂八档 `358/440/523/605/688/772/855/902 MHz`，VGPU `562500/587500/600000/612500/625000/668750/700000/718750 uV`；新增补丁 `0136` 在 topckgen probe 为 `mfg_pll_sel` 注册 `devm_mtk_clk_mux_notifier_register()`（`bypass_index=0`，经仅 clk26m 的 `mfg_ref_sel` parking），并修改 `0113` 只打印 `old != new` 的真实改频（上限 128）。Stage21b 实机最低证据见上文与下文阶段 3；更早 Stage20 单点 `358 MHz / 562500 uV` 与 `0112`（移除无条件 `pm_runtime_forbid()`，前 5 次 suspend/resume 日志）保留为回退基线。

### 阶段 1：真实 MT6315 VGPU 供电与单点 OPP（2026-12-23 实机验收通过）

分支 `stage19-gpu-vgpu-opp` 将归档 Stage11 的 `eb06c3d`、`8d5352a` 重放到 Stage18 基线上，合并为提交 `29176532`：

- `eb06c3d`：新增 `patches/0111-spmi-mediatek-extend-wfvldclr-timeout.patch`，把 SPMI PMIF 冷启动 `WFVLDCLR` 等待从正常命令超时放宽到 50 ms（公开上游同类修复）；此前 Stage8A 记录到 `failed to wait for SWINF_WFVLDCLR` 导致 MT6315 `Vgpu` 读电压 `-ETIMEDOUT`、probe `-110`。
- `8d5352a`：DTS 使用真实 `mediatek,mt6873-spmi` + `mt6315_7` 的 USID7 `VBUCK1`/`Vgpu`（300000–1193750 uV），MFG0 domain-supply 与 Panfrost `mali-supply` 改接该 regulator；GPU 单点 OPP `358 MHz / 562500 uV`，保留 DIS 电源域与 MFG0 `mfg` clock。

验收结果（2026-12-23 01:10:32 启动，01:12:24 正常关机回 Android）：内核 `7.3.8-gd764c0a58cb7-dirty`；日志无 `SWINF_WFVLDCLR`/`ETIMEDOUT`/probe 失败，Panfrost probe 成功（`mali-g57 id 0x9093`、`shader_present=0x50045`、`clock rate = 357999878 Hz`），硬件 GLES 渲染正常；`gpu sched timeout`、`AS_ACTIVE`、`wait_ready fail`、`reset failed`、`Oops`、`panic`、`WARNING` 均 0 命中；内建 Wi‑Fi `common driver init finish:0`/`wlanProbe: probe success`、触控、音频正常。限制：MT6315 驱动成功时不打印 probe 行，`562500 uV` 为 DTB OPP 配置值，尚未抓取运行中电压/OPP 遥测。详见 `wifi-port/reports/stage19-gpu-vgpu-opp.md` 第 7 节。

### 阶段 2：真正的 GPU runtime suspend/resume（Stage20，最低证据通过）

- 硬件口径：本机为 **MT6875（天玑820），Mali‑G57 MC5（5 个 shader core）**；MT6873（天玑800）是 MC4，不作 GPU 参考；**MT8192 同为 MC5，是主要参考**。本机 GPU 用 `MFG2..MFG6` 五个 core 域（`core0..core4`）。
- 归档 Stage12 `ba12f38`（补丁 `0112-panfrost-keep-non-rt-active.patch`）只是把 Stage8B 强制 active 改成“平台缺少 `GPU_PM_RT` 才 `pm_runtime_forbid`”；MT6875 当前 `pm_features` 仅 `GPU_PM_CLK_DIS | GPU_PM_VREG_OFF`，故该补丁仍保持 runtime-active，不省电。MT8192 同样不含 `GPU_PM_RT`，其通用路径依靠 GPU 自身 core power off + genpd 关 MFG2–6 域，resume 走 soft reset/power on/MMU/JM reset；本机只有一个 `CLK_MFG_BG3D` 时钟、无 bus/bus_ace 时钟，不宜盲开 `GPU_PM_RT`。
- 已实施（Stage20 `stage20-gpu-runtime-pm`，提交 `67ea124c2655894b8bb92beb561a286f9724852b`，补丁 `patches/0112-panfrost-allow-runtime-autosuspend.patch` 改 `panfrost_drv.c`/`panfrost_device.h`/`panfrost_device.c`）：移除 probe 的无条件 `pm_runtime_forbid()` 与旧 forced-active 日志，保留 `trace_armed`，对前 5 次成功返回的 runtime suspend/resume 计数并打印；未改 `pm_features`、DTS、OPP、Wi‑Fi。
- 实机结果（最低证据通过）：开机后 GPU 空闲约 4.08 s 自动挂起、桌面首帧唤醒；5 对 suspend/resume 全部成功（01:55:28.719–01:55:34.071），clock 357999878 Hz；全 boot 日志无 GPU timeout/AS_ACTIVE/wait_ready fail/reset failed/Oops/panic/WARNING:/Tainted；用户确认首次静止 20 s 后触摸/滑动/设置页正常、再静止后亮屏可渲染锁屏界面。
- 已知限制：6–10 个 idle→wake 循环未完成（用户快速点屏幕触发 Denial shell 锁屏/DPMS off，01:56:39；非 GPU 故障）；计数器仅前 5 次；亮屏白斜纹闪帧根因未定位，另列显示 DPMS wake 调查。回退为 Stage19 recovery（`e50d47ee…343d`）。

### 阶段 3：八档 GPU DVFS/OPP 与改频 parking（Stage21 失败 → Stage21b 最低证据通过，部分实机验收）

- Stage21 `stage21-gpu-dvfs`（`df4c39a`）：在 Stage20 上扩八档 OPP 并加只读 trace `0113`，CI 51134938624 success；但实机在 uptime 25.049926 s 出现 `PANFROST_TRACE wait_ready fail`（902 MHz/901999573 Hz、AS_ACTIVE stuck）、25.747620 s AS0 VA 0xCF00 EXECUTE TRANSLATION_FAULT_2、随后 `gpu sched timeout`/`soft reset timed out` 循环到约 190.88 s；未合入 main，证据 `wifi-port/reports/run-20261223-stage21-gpu-dvfs-fail-raw/` 与 `stage21-gpu-dvfs.md`。该故障时 devfreq 真实换频/换压，失败前有 605→523→902→855→…→902 等大幅跳档。
- 静态对照 6.18 既有修复 `0062`/`0064`：7.3 的 `0102` 建了 `mfg_bg3d → mfg_pll_sel → {mfg_ref_sel(clk26m), mfgpll_ck → mfgpll}`，但漏移植在 `mfg_pll_sel` 注册的 clock notifier；`mtk_pll_set_rate_regs()` 在活动 GPU 下直接改 PCW/PD 并仅 `udelay(20)`，没有先切到 26 MHz 停车再恢复。此为 Stage21 首要根因假设（静态因果+时序相符），非寄存器直接观测证明。
- Stage21b `stage21b-gpu-dvfs-parking`（`e9bf60c`）：新增 `0136` 注册 `devm_mtk_clk_mux_notifier_register(dev, mfg_pll_sel, nb)`，`bypass_index=0`（`mfg_ref_sel→clk26m`，两父级均 clk26m），`PRE_RATE_CHANGE` 停车、`POST/ABORT_RATE_CHANGE` 恢复；修改 `0113` 只记录真实频率变化。CI run 51240608099 success，recovery `a7f6d808…f8eee` 仅刷 recovery（boot 未动）。实机 Linux `7.3.8-g278d71d7805a-dirty` 两轮静止 20+s 后滑动/点击正常、无卡死/死机；只读 journal 证实 128 次真实换频（编号 1..128 连续，升 45/降 83，八档全部出现，902×45、855×13），硬件/VGPU 回读与 OPP 一致，47.067 s 空档后再次 358→902 成功，全程零 GPU fault/reset/devfreq 错误，约 203.9 s 后正常 Power Off。详见 `stage21b-gpu-dvfs-parking.md` 第 8 节与本文件验收章。
- 限制/后续：只算最低证据通过（部分实机验收）。打印上限后无 transition 行、runtime PM 只记录前 5 对（都在开机早期）、未直接读回 26 MHz parking、未测快速连点/锁屏息屏亮屏/长时间压力/完整 6–10 轮。没有证据要求先改 `udelay(20)`、PLL lock 或 VSRAM 耦合，后续若出现新故障再按新日志定位；当前保留 Stage20 单点恢复镜像作回退，boot 分区不改。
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
