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

当前默认配置把 Wi‑Fi 驱动内建进 `vmlinux`，不生成或加载外部 Wi‑Fi `.ko`，不依赖 `uname -r`/vermagic；详细配置与替代路线见 [`docs/STATUS.md`](docs/STATUS.md)。

## 文档与状态

- [`docs/STATUS.md`](docs/STATUS.md)：**唯一集中维护可变状态的文档**——当前默认路线与数值、实测边界、未完成项、分支/tag 现状与 CI 说明。
- [`docs/DT-GAP-ANALYSIS.md`](docs/DT-GAP-ANALYSIS.md)：主线设备树与原厂 vendor DT 的缺口对照与 disabled 节点可行性分析（2026-12-30 快照）。
- [`docs/PARTITIONING-AND-RESCUE.md`](docs/PARTITIONING-AND-RESCUE.md)：首次创建 `linuxdata`、写入 rootfs/recovery 与分层救砖手册。
- [`AGENTS.md`](AGENTS.md)：长期稳定的工程约束、设备纪律与改动流程。
- [`wifi/README.md`](wifi/README.md)：内建 Wi‑Fi 的来源、配置、验收明细与已知告警。
- [`panvk-v9/README.md`](panvk-v9/README.md)：可选 PanVK v9 用户态 ICD 的锁定输入、构建、安装布局与验证要求。
- [`.github/workflows/atom-build.yml`](.github/workflows/atom-build.yml)：内核与探针构建/检查、默认分支内核自动发布 Release 的实际定义；[`.github/workflows/panvk-v9-userspace.yml`](.github/workflows/panvk-v9-userspace.yml) 为可选手动用户态构建。

## 目录速览

```text
arch/arm64/boot/dts/mediatek/
    mt6875.dtsi, mt6875-atom-usb.dts      设备树单一真源
arch/arm64/configs/atom_defconfig            生产内核配置
drivers/misc/mediatek/connectivity/          内建 Wi-Fi vendor/adaptor/gen4m + 7.3 shim
wifi/                                        Wi-Fi 构建配置、探针与说明
configs/                                     参考配置片段（诊断配置不并入生产）
panvk-v9/                                    可选 PanVK v9 用户态构建输入与锁定清单
tools/panvk-v9/                              overlay/recovery 辅助脚本
tools/atom-boot/                             initramfs init、救援画面与 recovery/boot 镜像打包工具
tools/atom-audio-tone.c                      音频测试辅助
docs/STATUS.md                               唯一集中维护可变状态的文档
docs/PARTITIONING-AND-RESCUE.md               分区、首次安装与救砖手册
docs/legacy/                                 早期 bring-up 历史快照（仅追溯）
.github/workflows/atom-build.yml             内核 + 内建 Wi-Fi 主构建
AGENTS.md                                    长期工程约束与入口指针
```

## 致谢

- 项目维护、实机验证：[a776058959](https://github.com/a776058959)
- AI 实现与验证：DeepSeek Harness（模型：DeepSeek v4.1 Flash），负责内核与驱动修改、文档、CI、镜像打包及日志分析
- 外部模型分析参考：Claude、Gemini、GPT（问题分析与建议，不代表代码作者）

## 重要边界

- 本仓库只含源码与辅助脚本，**不含**固件、NVRAM、校准数据、rootfs、镜像或预编译 `.ko`。运行时所需固件/NVRAM 由设备上系统分区提供。
- CI 的 `Image.gz` 与 DTB 不是可直接刷写的镜像；`tools/atom-boot/` 提供 initramfs init、救援工具与 recovery/boot 打包器源码，busybox 基础 cpio、模板镜像与 rootfs 仍在本地提供、不入库。
- 当前设备流程只写 `recovery` 并回读校验，保持原厂 `boot` 不变；不自动重启/关机，由用户手动进入测试系统。
- 核心功能保持发行版无关；不要把 Arch、Denial、PipeWire/WirePlumber 的特定路径或格式写死进内核修复。
- 未完成或未验收的能力不得外推为已支持；当前未完成项、默认路线与实测边界统一见 [`docs/STATUS.md`](docs/STATUS.md)。
