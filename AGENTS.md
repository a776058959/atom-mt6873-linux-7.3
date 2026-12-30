# AGENTS.md — Atom MT6875 Linux 7.3.8

本文件面向后续维护者与 AI Agent，只记录长期稳定的工程规则、职责分工与入口指针。**当前默认路线、具体数值、实测边界、未完成项、分支/tag 与 CI 参数等易变内容统一集中在 [`docs/STATUS.md`](docs/STATUS.md)**，本文件不复制这些内容；需要更新状态时只改 `docs/STATUS.md`。

## 文档职责与阅读顺序

1. [`docs/STATUS.md`](docs/STATUS.md)：**唯一集中维护可变状态的文档**，包括当前默认路线与数值、实测边界、未完成项、分支/tag 现状、构建与 CI 说明。
2. 本文件：长期有效的工程约束、雷区、设备纪律与改动流程。
3. [`README.md`](README.md)、[`wifi/README.md`](wifi/README.md)、[`panvk-v9/README.md`](panvk-v9/README.md)：项目简介与子系统说明。
4. `.github/workflows/` 与源码树：可执行的真源；文档与当前源码/工作流不一致时，以源码/工作流为准并同步文档。
5. `docs/legacy/`：早期 bring-up 历史快照，只作追溯，不代表当前状态。

## 文档同步约束（完成定义）

任何功能、代码、设备树、配置、工作流或实测边界变化，都必须评估受影响的文档，并在同一提交或紧随的文档提交中同步；有影响的文档未同步，视为改动未完成。每次改动按以下矩阵核对：

| 变更范围 | 必须评估/更新的文档 |
|---|---|
| 当前默认路线/数值、已验证或未完成能力、实测边界、分支/tag 与 CI 现状 | `docs/STATUS.md` |
| 设备树节点的增删/启用、主线与原厂 DTS 缺口、disabled 节点策略 | `docs/DT-GAP-ANALYSIS.md`，并同步 `docs/STATUS.md` |
| 项目简介、快速构建命令、目录速览、长期边界 | `README.md` |
| 长期工程规则、设备纪律、改动流程约束 | `AGENTS.md`（只写稳定规则，不写易变实测数字、阶段名或当前状态） |
| Wi-Fi 或 PanVK 子系统的构建、配置、验收、限制或替代路线 | 对应 `wifi/README.md` / `panvk-v9/README.md`，并同步 `docs/STATUS.md` |
| 生产配置符号、依赖、CI 步骤/断言/工件名 | `arch/arm64/configs/atom_defconfig`、`docs/STATUS.md` 的构建与 CI 章节，以及对应的 `configs/` 或 `.github/workflows/`（按实际改动） |
| 新增长期脚本、工具或测试入口 | `README.md` 目录速览与对应子系统 README（如有），并评估 `docs/STATUS.md` |

同步要求：

- 文档只描述当前源码、工作流和实测事实；完成某项缺口后更新对应未完成表述并保留其历史条件，不把历史阶段名或旧实测写成当前默认。
- 提交前检查受影响文档与 `git diff` 是否一致、链接/文件名是否仍有效；无法实机验证时明确写“未验证/待实机”，不写成“已通过”。

## 项目身份与命名

- 设备：Redmi 10X 5G（型号 `M2004J7AC`，代号 `atom`，设备树/主板标识 `pearl`）。
- SoC：营销名天玑 820，软件平台标识 **MT6875**，大量可复用上游代码仍使用平台名 **mt6873**。
- 关键硬件：ARM64 8 核（4×Cortex-A55 + 4×Cortex-A76）、Mali-G57 MC5（Panfrost）、FT3518 触控、Samsung S6E8FC01 面板、MT6359 主 PMIC、MT6315 副 PMIC、MT6360 充电/Type-C、内置 Wi-Fi（gen4m/WMT 路径）。
- 内核：Linux **7.3.8**（来源 tarball 与校验值见 `docs/STATUS.md`）。默认分支：**`mainline-7.3.8`**，仓库根目录就是可 `make` 的完整内核源码树。
- 远端：GitHub `atom-mt6873-linux-7.3`（`origin`，地址见 `git remote -v`）。

命名约定：本项目自行编写的文件、符号、compatible 与设备树宏使用 `mt6875`；直接复用的上游 mt6873 代码保持原名，不要只为统一名字批量重命名。

## 源码维护入口

修改前先认准以下位置，避免在多个副本间漂移：

| 内容 | 维护位置 |
|---|---|
| SoC / 板级设备树 | `arch/arm64/boot/dts/mediatek/mt6875.dtsi`、`mt6875-atom-usb.dts` |
| 生产内核配置 | `arch/arm64/configs/atom_defconfig` |
| MediaTek 主线驱动补丁结果 | `drivers/`、`include/`、`sound/` 等 Linux 源码树 |
| 内建 Wi-Fi 源码 | `drivers/misc/mediatek/connectivity/`（含 `vendor/`、`shim/` 与构建 Makefile） |
| Wi-Fi 配置与探针 | `wifi/config-builtin.mk`、`wifi/config.mk`、`wifi/probe/`、`wifi/build/run_probe.sh` |
| 可选 PanVK v9 用户态源码与锁定输入 | `panvk-v9/`（`inputs/`、`inputs.lock.env`、`scripts/build-panvk-v9.sh`） |
| PanVK/发布辅助脚本 | `tools/panvk-v9/` |
| 音频测试辅助 | `tools/atom-audio-tone.c`、`tools/atom-audio-test.service` |
| 参考配置片段 | `configs/`（说明性质，**不替代** `atom_defconfig`；诊断配置不并入生产配置） |
| CI | `.github/workflows/atom-build.yml`、`.github/workflows/panvk-v9-userspace.yml` |
| 子系统状态、默认路线与替代方案 | `docs/STATUS.md`、`wifi/README.md`、`panvk-v9/README.md` |

`wifi/` 根目录保留构建配置、探针和报告；可编译的 vendor/adaptor/gen4m 源码树已经归并到 `drivers/misc/mediatek/connectivity/`。不要再从旧分支复制 `wifi/vendor/` 或 `wifi/shim/` 覆盖新树。

仓库**不包含**固件、NVRAM、Wi-Fi 校准数据、rootfs、镜像、`.ko` 预编译件或私有签名材料。运行时所需固件/NVRAM 由设备系统分区提供。

## 构建与验证原则

- 依赖、本地构建命令、产物、必需配置符号、CI 工作流步骤/参数与工件命名统一见 [`docs/STATUS.md`](docs/STATUS.md) 的「构建、配置与 CI」以及 `.github/workflows/atom-build.yml`。本文件不再复制会变化的命令与参数。
- 生产配置唯一真源是 `arch/arm64/configs/atom_defconfig`；`configs/` 只是参考片段，诊断配置默认不并入生产配置。
- 修改驱动、配置或 Kconfig 依赖时，同步评估 `atom_defconfig` 与 CI 断言；不要引入新依赖却不更新配置/断言。
- 提交前清除构建产物（`.config`、`.o`、`.dtb`、`Image*`、`.ccache` 等），不把构建产物入库。
- 本地缺少交叉工具链或无法编译时，以 CI 结果为准，不把“未编译”写成“已通过”。
- 构建/CI 通过只代表可编译，不等于实机验收；涉及寄存器、供电、时钟、复位顺序的改动必须在目标设备或证据覆盖范围明确的等价环境确认。
- 当前默认的 Wi-Fi 内建、加密符号等依赖属于当前已验证路线；替代路线作为独立方案评估，需写清版本耦合与验证边界，不与当前默认配置混用。
- 修改 CI 时保持工件命名与已有发布辅助脚本兼容（当前命名见 `docs/STATUS.md`）。

## 设备操作与验证纪律

- 默认验证流程**只写 `recovery` 分区**并回读哈希校验；保持原厂 `boot` 作为回滚基线，不改写分区表。其他启动/刷写路线（如显式设计并验证的中间引导器方案）技术上也存在，但应作为单独方案，在设备所有者明确同意、做好备份/回滚并单独验证后再采用。
- 默认不由 Agent 自动重启或关机，由用户手动重启进入测试系统；其他自动化流程由设备所有者明确安排节奏与回滚。
- 串口调试默认 **115200**（实际启动控制台以当前镜像/DTS 为准）；操作设备前先确认串口与 `adb` 状态。
- 不抢用户前台窗口、不自动弹窗或启动可见 GUI；需要 GUI 的验证由用户手动执行或明确授权，命令行/日志/文件哈希/计数可后台完成。
- 任何刷写方案都保留当前镜像备份，只写目标分区，写后回读校验；异常断电/重启后先查 `pstore`（`/sys/fs/pstore/console-ramoops-*`），不要未查证就归因于 GPU/CPU。
- 未核实的寄存器偏移、位定义、时钟、供电与延时不得盲写；必须先有厂商源码、主线同源驱动、DTS 或实机只读证据。不要伪造 compatible 让其他 SoC quirk 生效。
- 核心功能（CPU/GPU/音频/Wi-Fi 等）保持发行版无关：修复放在内核/标准接口/硬件协商层，不写死 Arch、Denial、PipeWire、WirePlumber 等发行版专有路径或格式；非核心外设驱动可按发行版打包。评估发行版特定方案应作为单独路线，不混入核心默认。
- 具体未完成项、已验收边界与暂停项见 `docs/STATUS.md`；未在 `docs/STATUS.md` 列为已验证的能力不要声称支持。

## 长期工程原则

- 做最小完整改动，优先保留当前默认路线已验证的修复；不顺手重构 vendor 代码、不批量重命名 mt6873、不删除旧 CPU/GPU 路线材料。
- 替代路线在独立实验分支验证，成熟后再决定是否迁移，勿混入默认分支。
- 当前默认实现不是唯一可行方案；其他经充分验证的路线可在独立分支评估。当前默认路线、数值与替代方案记录以 `docs/STATUS.md` 为准。
- 已推送历史只追加不重写：**禁止 force-push、rebase 改写或删除分支/tag**。历史分支/验收 tag 与旧资料保留用于对比和回退；需要修正追加新提交。
- 旧分支的 `patches/`、`dts/`、`wifi/vendor`、`wifi/shim`、`wifi/build/intree` 不复制到新树；其内容已换算为普通 Git 提交。追溯历史查旧分支或 Git 历史，不要重复应用旧补丁。
- 对外文档用中性技术口吻：说明适用设备/条件、步骤、校验、限制；不写个人身份信息、私有路径、聊天截图、账号/令牌或“作者设备”叙事。
- Windows 下 `core.ignorecase=true` 时上游 `.gitignore` 会把 `*.S` 当作 `*.s` 并忽略点目录与 `*.patch`；新增 `*.S`、`.github/` 文件或 `panvk-v9/inputs/*.patch` 时用 `git add -f`，并检查 `git status --ignored` 是否还有源码漏网。

## 改动流程与提交要求

1. 先读 `docs/STATUS.md`、本文件与相关子系统 README；需要历史查旧分支/tag，不改写历史。
2. 做最小完整改动；修改驱动时同步评估 DTS/config/文档/CI 并可复现地验证。
3. 每处改动说明“为什么”和影响范围；文档改动同样保持职责边界——**易变状态只更新 `docs/STATUS.md`，不要回流到本文件**。
4. 本地至少做静态校验：`git diff --check`，相关 C 文件语法/编译（条件允许），YAML 解析，配置符号检查，确认无构建产物入库；无法编译时说明以 CI 为准。
5. 提交信息用清晰英文短标题（可用 `subsystem: summary`），正文写实测/验证限制。
6. 不自动执行 `git push`/刷机/重启等有外部副作用的动作，除非当前任务明确要求并由用户确认；未经明确授权不得删除旧分支、历史 tag 或旧文档。
