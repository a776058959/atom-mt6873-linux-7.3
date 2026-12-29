# atom-mt6873-linux-7.3

Redmi 10X 5G（`atom` / `M2004J7AC`）的 **Linux 7.3.8** 主线移植，面向 MT6875（软件平台标识 `mt6873`，天玑 820 / Mali-G57 MC5）。

默认分支 **`mainline-7.3.8`** 是完整的内核源码树：仓库根目录可直接 `make`，不再依赖 CI 下载 tarball、打补丁队列、复制 DTS 或 staging Wi-Fi 源码。

## 快速构建

依赖（Debian/Ubuntu 示例）：

```sh
sudo apt-get update
sudo apt-get install -y gcc-aarch64-linux-gnu bc bison flex \
  libssl-dev libelf-dev device-tree-compiler ccache
```

配置与编译：

```sh
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- atom_defconfig
make -j"$(nproc)" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
  CC="ccache aarch64-linux-gnu-gcc" HOSTCC="ccache gcc" \
  Image.gz mediatek/mt6875-atom-usb.dtb
```

产物：

- `arch/arm64/boot/Image.gz`
- `arch/arm64/boot/dts/mediatek/mt6875-atom-usb.dtb`
- `vmlinux`、`System.map`

Wi‑Fi 驱动内建进 `vmlinux`，不生成或加载外部 Wi‑Fi `.ko`，不依赖 `uname -r`/vermagic。构建与检查细节、设备验证纪律、已验证边界和禁止顺手改动的部分见 [`AGENTS.md`](AGENTS.md)。

## 当前状态

状态日期：2026-12-30。完整细节与证据口径见 [`docs/STATUS.md`](docs/STATUS.md)。

| 子系统 | 状态 | 说明 |
|---|---|---|
| 启动与桌面 | 可用 | 主线 7.3.8 可进入 Denial 桌面；`recovery` 分区启动方案，原厂 `boot` 未改写 |
| 显示 / 背光 | 可用 | MediaTek DRM + Samsung S6E8FC01 面板；正常亮度路径 |
| 触控 | 可用 | FocalTech FT3518 / `edt-ft5x06`；MT6875 I2C 分频修复后稳定约 180 Hz 上报 |
| CPU 调频 | 已实机验收（阶段边界见下） | 主线 CCF + `mediatek-cpufreq` + 16 档真实 OPP；持续档 A55 1.625 GHz / A76 2.133 GHz，分级自动 boost 5 s Peak → 30 s Mid → 持续；Stage42 五项功能测试通过，未另跑 900 s |
| GPU | 部分验收 / 候选 | Panfrost + 真实 MT6315 VGPU 供电 + 八档 OPP；Stage31 的 `mfg1` 四组 AXI 总线保护在干净 `auto` 下通过 440 s、128 次换频、零故障；长时间反复 runtime suspend/resume 仍未最终验收 |
| 音频输出 | 可用 | MT6359 + CS35L41（ASP）；内核按格式/速率自动计算 SCLK，增益平台上限已设；扬声器与 PipeWire 实机可闻 |
| Wi‑Fi | 已验收并内建 | 2.4 GHz / 5 GHz 单 STA、已连接态直接切换 SSID、断开重连、首次扫描；无外部模块依赖 |
| 麦克风 / 蓝牙 / GPS / 摄像头 / 基带 | 未实现或未启用 | 麦克风仅有只读可行性评估，其余未移植 |

## 分支模型

- **`mainline-7.3.8`**：默认分支，完整 Linux 7.3.8 源码树；集成所有移植改动、CI、ccache、文档与辅助脚本。
- `main`、`stage*`、`archive/*`：历史开发、试验和验收分支，全部保留；不要再向它们合并或改写历史。
- 保留的验收 tag：`stage18-wifi-accepted`、`stage19-gpu-accepted`、`stage20-gpu-runtime-pm-accepted`、`stage21b-gpu-dvfs-accepted`。
- 旧分支上的补丁队列已换算为 `mainline-7.3.8` 上的普通提交；旧 `patches/` 与旧 staging 目录不再需要、也不在新树中。

## 目录速览

```text
arch/arm64/boot/dts/mediatek/
    mt6875.dtsi, mt6875-atom-usb.dts      当前设备树单一真源
arch/arm64/configs/atom_defconfig          生产内核配置
drivers/misc/mediatek/connectivity/        内建 Wi-Fi vendor/adaptor/gen4m + 7.3 shim
wifi/                                      Wi-Fi 构建配置、探针与说明
configs/                                   参考配置片段（诊断配置禁止并入生产）
panvk-v9/                                  可选 PanVK v9 用户态构建输入与锁定清单
tools/panvk-v9/                            overlay/recovery 辅助脚本
tools/atom-audio-tone.c                    音频测试辅助
docs/STATUS.md                             当前状态、验收边界与路线
docs/legacy/                               早期 bring-up 历史快照（仅追溯）
.github/workflows/atom-build.yml           内核 + 内建 Wi-Fi 主构建
.github/workflows/panvk-v9-userspace.yml   可选 PanVK v9 用户态构建
AGENTS.md                                  面向后续 AI/维护者的工程约束
```

## CI

- **`atom-build.yml`**：响应推送到 `mainline-7.3.8`、指向该分支的 PR 及 `workflow_dispatch`。
  - 安装交叉工具链与 `ccache`，恢复/保存 `.ccache`（上限 500 MiB，精确 key + ref 前缀恢复）；
  - 生成配置并断言 Wi‑Fi/加密/UFS/PMIC/kexec 等必需符号；
  - 构建 `Image.gz`、`mt6875-atom-usb.dtb` 与三个静态 Wi‑Fi 探针工具；
  - 检查 `System.map`/`vmlinux` 内建符号、WEXT 保护和“无 Wi‑Fi `.ko`”；
  - 上传 `stage15-wifi-probe-<run_id>-<attempt>` 工件（含日志）。
  - 可选的 `wpa_supplicant` 便携运行库下载失败不阻塞内核构建。
- **`panvk-v9-userspace.yml` / `release-bundle`**：仅手动 `workflow_dispatch` 构建可选 PanVK v9 用户态 ICD 与组合发布包，不属于内核产物，也不改变内核电源策略。
- `wifi/README.md` 记录 Wi‑Fi 来源、配置、已验收项和已知非阻塞告警；`panvk-v9/README.md` 记录可选用户态 ICD 的锁定输入、安装布局与验证要求。

## 重要边界

- 本仓库只含源码与辅助脚本，**不含**固件、NVRAM、校准数据、rootfs、镜像或预编译 `.ko`。运行时所需固件/NVRAM 由设备上系统分区提供。
- CI 的 `Image.gz` 与 DTB 不是可直接刷写的 recovery；recovery/rootfs 封装所需的私有模板与 initramfs 不入库。
- 当前设备流程只写 `recovery` 并回读校验，保持原厂 `boot` 不变；不自动重启/关机，由用户手动进入测试系统。
- 核心功能保持发行版无关；不要把 Arch、Denial、PipeWire/WirePlumber 的特定路径或格式写死进内核修复。
- 未完成项（麦克风、蓝牙、GPS、摄像头、基带、Wi‑Fi AP/P2P/长时压力、GPU 长时间 runtime PM 反复验证等）不能被外推为已支持。

更多工程约定与雷区见 [`AGENTS.md`](AGENTS.md) 和 [`docs/STATUS.md`](docs/STATUS.md)。
