# MT6875 主线 Linux 7.3.8 项目状态与路线图

状态日期：2026-12-23

## 验收基线

- 仓库：`a776058959/atom-mt6873-linux-7.3`
- `main`：`31d45a8d0447ee8145463a515c9e3950cc912d64`（tag `stage18-wifi-accepted`）
- 同内容分支：`stage18-wifi-builtin`（同一 commit）
- 最终验收 CI：run `51103337155`（`success`，`builtin-check.txt` PASS，0 error；vendor 历史告警数量与基线一致，无新增告警）
- 实机候选 recovery SHA-256：`a6ac2f09a6e53418a6300ed2574ba066d080617cec251f3964cdf9911c2fa1c2`；仅写入 `recovery` 并回读一致，`boot` 始终未改写。
- 2026-12-17 的 GPU Stage11/12 未验收候选完整保存在归档分支 `archive/gpu-stage11-stage12-candidate`（旧 main `ba12f388af6330543d50b7d9df379698578b85ab`），不在当前稳定 `main` 中。

## 已验证能力

| 能力 | 当前状态 | 备注 |
|---|---|---|
| 主线启动 / Denial 桌面 | 已验收 | Linux 7.3.8；能进桌面并正常使用 |
| 显示 / 背光 | 已验收 | 面板与显示链路可用；GPU bring-up 期间保持 DIS 域正常 |
| 触控 | 已验收 | FT3518；400 kHz I2C 修复后稳定约 180 Hz |
| GPU 渲染 | 可用（固定 bring-up 策略） | Panfrost；358 MHz bring-up 频点、VGPU 800 mV 固定代理、runtime 强制 active |
| 音频输出 | 已验收 | MT6359 + CS35L41；内核自动计算 SCLK/格式；PipeWire 下播放实机可闻 |
| 麦克风采集 | 暂缓 | 只读可行性评估完成，采集驱动与 DTS/机器驱动修改尚未实施 |
| Wi‑Fi | **已验收并内建** | 2.4 GHz / 5 GHz STA、直接切换 SSID、断开后重连、首次扫描列表均通过；不依赖 `.ko` / 内核版本号 |
| systemd-resolved | 已验收 | WEXT 修复后启动无 `invalid ifindex 0` 断言/重启 |
| Bluetooth / GPS | 未启用 | 未移植，不影响当前 WLAN；会产生可选组件 `ret:-1` 日志 |

详细的 Wi‑Fi 来源、配置、已验证项与告警见 [../wifi/README.md](../wifi/README.md)。

## 后续路线一：GPU 供电与省电

当前稳定 `main` 的保守基线：`dts/mt6875-atom-usb.dts` 用 `atom_vgpu_on` 固定 800 mV always-on 代理；Panfrost 补丁 `0107` 在 probe 中 `pm_runtime_forbid()` 强制 runtime-active，避免挂起后丢失 GPU 状态。这保证了正确性，但**不是省电状态**。

### 阶段 1：真实 MT6315 VGPU 供电与单点 OPP（先降电压，未实机验收）

归档分支 `archive/gpu-stage11-stage12-candidate` 已有三个候选提交，应从最新 `main` 另起实验分支验证，不直接并入稳定 `main`：

- `eb06c3d`：新增 `patches/0111-spmi-mediatek-extend-wfvldclr-timeout.patch`，把 SPMI PMIF 冷启动 `WFVLDCLR` 等待从正常命令超时放宽到 50 ms（公开上游同类修复）；此前 Stage8A 记录到 `failed to wait for SWINF_WFVLDCLR` 导致 MT6315 `Vgpu` 读电压 `-ETIMEDOUT`、probe `-110`。
- `8d5352a`：DTS 使用真实 `mediatek,mt6873-spmi` + `mt6315_7` 的 USID7 `VBUCK1`/`Vgpu`（300000–1193750 uV），MFG0 domain-supply 与 Panfrost `mali-supply` 改接该 regulator；GPU 单点 OPP `358 MHz / 562500 uV`，保留 DIS 电源域与 MFG0 `mfg` clock。

实机验收要点（尚待执行）：
1. 仅刷 `recovery` 启动，`dmesg` 检查 SPMI 无 `SWINF_WFVLDCLR` 超时、MT6315 7 regulator probe 成功、Vgpu 电压/消费者正常、不再走 800 mV 固定代理；
2. 桌面/显示/触控正常，GPU 渲染工作正常，无 `gpu sched timeout`、`AS_ACTIVE`、`wait_ready fail`、reset failed；
3. 通过后才把真实供电/OPP 作为新基线；若仍失败，下一步只补 PMIF 失败路径的时钟/寄存器状态诊断，不盲改硬件。

### 阶段 2：真正的 GPU runtime suspend/resume（当前最大省电缺口）

- 归档提交 `ba12f38`（补丁 `0112-panfrost-keep-non-rt-active.patch`）只是把 Stage8B 的强制 active 改成“平台缺少 `GPU_PM_RT` 才 `pm_runtime_forbid`”，并改善日志；MT6875 的能力位目前仍只有 `GPU_PM_CLK_DIS | GPU_PM_VREG_OFF`，所以**该补丁仍保持 runtime-active，不节省待机功耗**。
- 要真正省电：为 MT6875 实现并验证安全的 suspend/resume 序列——GPU 核心/层级电源域（MFG0–6 中包含 core 的域）、GPU 时钟、总线保护/稳压、复位，以及掉电后 BG3D、JS、MMU 等状态恢复；同时 DIS 域不能受影响。挂起后由渲染/提交作业唤醒，需通过重复 idle→autosuspend→wake 与渲染/虚拟内存回归，无 timeout/fault/reset 后才可移除 forced-active（必要时为平台增加 `GPU_PM_RT` 能力或专用 runtime PM 实现）。
- 完成前不要把 `pm_runtime_forbid` 直接删除：历史 Stage8 系列已显示状态恢复不完整时会出现 GPU 卡死/超时。

### 阶段 3：多档 DVFS/OPP（性能与负载下省电）

- 目前只有 bootloader 选定的 358 MHz 单一 bring-up 频点；在真实稳压与 runtime PM 稳定后，再补多频点/电压表、OPP 与 devfreq/governor，验证负载下动态调频调压、热稳定与游戏/UI 流畅度。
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
