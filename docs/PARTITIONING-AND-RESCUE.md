# Atom MT6875 分区、首次安装与救砖手册

本手册面向 Redmi 10X 5G 用户，说明如何为独立 Linux rootfs 创建 `linuxdata` 分区、写入 rootfs 与 recovery，以及启动失败后的分层恢复流程。

适用范围：型号 `M2004J7AC`、设备代号 `pearl`、板级标识 `atom`、软件平台 `mt6873` / 天玑 820（MT6875）、UFS 存储，且 `boot` 保持原厂镜像。其他存储配置、改版主板或已经修改过 `boot` 的设备，请先按设备实际布局重新核对，不要套用本文的偏移与镜像。

> **先看这一节**
>
> - 本手册中的重分区是**一次性安装步骤**，会清空 Android 用户数据。日常内核更新只写 `recovery`，不改 `boot`、不改 `linuxdata`、不改分区表。
> - 开始前必须能够恢复原厂系统：已保存设备 GPT、启动链和板级分区备份，并准备好与机型匹配的原厂线刷包。
> - `atom-boot-UNTESTED.img` 只做过结构校验，未在实机启动；不要把它用于安装或救砖。`Image.gz`、DTB 也不是可直接刷入的分区镜像。
> - 重分区、格式化下载与 rootfs 写入过程中不要断开 USB、断电或强制重启。

文中的 shell 代码块按 POSIX shell（Linux、WSL、MSYS/Git Bash）书写；Windows PowerShell 或 `cmd` 需要按各自规则改写引号。Windows 下也可用 `Get-FileHash -Algorithm SHA256 <文件名>` 计算哈希。

## 1. 分区与启动关系

| 分区或对象 | 作用 | 本手册中的处理 |
|---|---|---|
| `linuxdata` | 独立 ext4 分区，存放 Arch Linux ARM / Denial 或自行准备的 rootfs | 首次安装时创建；写入 rootfs 时覆盖 |
| `recovery` | 128 MiB。写入 `atom-recovery.img` 后用于启动主线 Linux 内核与 initramfs；写回原厂镜像后为原厂 recovery | 日常只更新此分区 |
| `boot` | 64 MiB，原厂 Android 内核与 ramdisk | 保持原样；仅在明确采用 boot 方案时单独设计、备份和验证 |
| `userdata` | Android 用户数据 | 重分区时调整容量并清空 |
| `misc` | 启动控制块（BCB） | 初始化脚本会清理启动标记；不要手工写入 |
| `pgpt` / `sgpt` | 主、备 GPT | 由分区工具或原厂完整固件维护；不要手工写入 |
| `vbmeta` / `dtbo` | Android 验证与设备树覆盖 | 沿用匹配原厂镜像；不要跨机型替换 |

2026-12-30 的双镜像 Release 同时提供 recovery 版与 boot 版：

- [Atom MT6875 Linux 7.3.8 双镜像 Release](https://github.com/a776058959/atom-mt6873-linux-7.3/releases/tag/kernel-v7.3.8-20261230-8bccf0876)
- `atom-recovery.img`：已实机验证 rootfs 自动发现、挂载、扩容与救援模式，是本手册使用的 recovery 镜像。
- `atom-boot-UNTESTED.img`：仅完成头部、载荷边界与 AVB 元数据保留检查，未实机验证，不进入本手册步骤。

## 2. 操作前检查与备份

### 2.1 核对设备

设备处于 Android 且已连接 USB 调试时执行：

```sh
adb devices
adb shell getprop ro.product.model
adb shell getprop ro.product.device
adb shell getprop ro.product.board
adb shell getprop ro.boot.hardware
adb shell getprop ro.boot.flash.locked
```

预期值：

```text
M2004J7AC
pearl
atom
mt6873
0
```

`ro.boot.flash.locked=1` 表示 Bootloader 仍未解锁。解锁会清空数据，需先完成解锁并确认解锁状态，再做备份与分区操作。

### 2.2 查看是否已有 `linuxdata`

设备已有 root 权限时执行：

```sh
adb shell su -c 'ls -l /dev/block/by-name/linuxdata'
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/linuxdata'
```

若分区已存在且容量不小于 `8589901824` B，跳过第 3 节的重分区，直接进入第 4 节写入 rootfs。若命令报告 `linuxdata` 不存在，再阅读第 3 节。

### 2.3 完成备份

重分区前至少保存以下内容，并逐项记录 SHA-256：

1. Android 个人数据，并确认备份可以正常读取和恢复。
2. `pgpt`、`sgpt` 和完整的 GPT 清单。
3. `boot`、`recovery`、`vbmeta`、`vbmeta_system`、`vbmeta_vendor`、`dtbo`。
4. 板级与校准分区：`nvram`、`nvcfg`、`nvdata`、`persist`、`proinfo`、`protect1`、`protect2`、`seccfg`、`otp`、`frp` 等；按实际 GPT 完整备份。
5. 与设备版本匹配的原厂线刷包。已知参考版本为 **V13.0.8.0.SJHCNXM（12.0 CN）**，使用前仍须核对设备当前版本与包内校验文件。

备份放在独立目录并保留离线副本。`nvram`、`nvdata`、`persist`、`proinfo` 等数据与单台设备绑定，不要使用其他设备的板级备份。

## 3. 一次性创建 `linuxdata`

本节使用外部附件 `MT6873_scatter_v6_linuxdata.txt`。该文件不在仓库内，其 SHA-256 应为：

```text
68c69c370b330b9936e5420c409e71cd2996e904dcdb8baca8c689c8b8609639
```

文件同时包含 EMMC 与 UFS 两段模板。实际设备走 **UFS 段（`storage: HW_STORAGE_UFS` / `UFS_LU2`）**；在刷写工具中确认当前使用的是 UFS 布局。若工具只显示 EMMC 布局、分区尺寸不同，或 scatter 哈希不一致，停止操作。

### 3.1 目标布局

UFS 段的关键分区核对值如下，地址均为 `UFS_LU2` 内的线性地址：

| 分区 | 起点 | 大小 | 字节数 | 说明 |
|---|---:|---:|---:|---|
| `userdata` | `0x2d7800000` | `0x18f27f8000` | 107,147,657,216（约 99.789 GiB） | 由原厂 12 GiB 扩大；重分区后为空 |
| `linuxdata` | `0x1bca000000` | `0x1ffff8000` | 8,589,901,824（约 8 GiB） | 新增 ext4 分区，供 rootfs 使用 |
| `recovery` | `0x8000` | `0x8000000` | 134,217,728（128 MiB） | 原厂包或自定义 recovery 各自占用整个分区 |
| `boot` | `0x38680000` | `0x4000000` | 67,108,864（64 MiB） | 本手册不改写 |
| `misc` | `0x8008000` | `0x400000` | 4,194,304（4 MiB） | 本手册不手工读写 |

`linuxdata` 的范围是 `0x1bca000000..0x1dc9ff8000`，`userdata` 的范围是 `0x2d7800000..0x1bc9ff8000`。scatter 里的 `pgpt`、`sgpt`、`flashinfo` 等条目由工具按自身规则处理，其中 `flashinfo` 的 `0xFFFF0020` 一类地址是预留哨兵，不是手工写入目标。

### 3.2 使用 SP Flash Tool 重写 GPT

1. 在 Windows 上准备适配该平台的 **SP Flash Tool** 和版本匹配的原厂 fastboot ROM。把 ROM 的 `images` 目录完整复制为工作副本，原件保持不动。
2. 将 `MT6873_scatter_v6_linuxdata.txt` 放入工作副本的 `images` 目录。保留原厂 `MT6873_Android_scatter.txt` 供对照和恢复使用。
3. 在 SP Flash Tool 中加载自定义 scatter。确认存储类型为 **UFS**，并核对 `userdata`、`linuxdata` 的大小与起点符合上表。
4. 确认工作副本中的匹配原厂镜像（含 `boot`、`recovery`、`super` 等）已完整加载，再选择 **Format All + Download**（或该工具版本中明确执行全量格式化并重写分区的模式）完成刷写。此过程会重写 GPT、清空 Android 数据并重新安装原厂 Android 与 recovery。
5. 只做局部分区下载不等于更新分区表，不要用 `Download Only` 假定 `linuxdata` 已创建。
6. 放置设备直到工具明确完成，不要中途拔线或强制重启。

### 3.3 重分区后验证

先让 Android 正常启动，再执行：

```sh
adb shell su -c 'ls -l /dev/block/by-name/linuxdata /dev/block/by-name/userdata'
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/linuxdata'
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/userdata'
```

预期结果为：

```text
linuxdata 8589901824
userdata 107147657216
```

确认 Android 可以进入桌面、分区名称和容量一致后，再继续写入 rootfs。若 Android 未启动、分区缺失或容量不符，停在此处，转入第 6 节的分层恢复。

## 4. 写入 rootfs 与 recovery

### 4.1 校验文件

Release 提供的是内核、DTB、recovery 镜像及校验表；rootfs 与 scatter 属于单独分发的配套材料。准备以下外部文件：

- 2026-12-30 Release 中的 `atom-recovery.img` 与 `SHA256SUMS.txt`；
- 2026-12-24 的 `atom-rootfs-20261224.img.zst` 与随包 `SHA256SUMS.txt`；
- 如尚未分区，还需要第 3 节使用的 scatter。

在 Linux、WSL 或 MSYS/Git Bash 中运行：

```sh
sha256sum atom-recovery.img atom-rootfs-20261224.img.zst
zstd -t atom-rootfs-20261224.img.zst
```

文件哈希必须与各自发布包的 `SHA256SUMS.txt` 一致；压缩包完整性检查应通过。不要从其他机型或其他版本混用 recovery、rootfs 与 scatter。

### 4.2 只写 `recovery`

设备启动到 Android 且具备 root 写入通道时执行：

```sh
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/recovery'
adb push atom-recovery.img /data/local/tmp/atom-recovery.img
adb shell su -c 'dd if=/data/local/tmp/atom-recovery.img of=/dev/block/by-name/recovery bs=4M conv=fsync'
adb shell su -c 'sync'
adb shell su -c 'sha256sum /dev/block/by-name/recovery'
```

`blockdev` 应返回 `134217728`。写入后的 SHA-256 必须与本地 `atom-recovery.img` 相同。不要同时写入 `boot`，也不要写入 `preloader`、`lk`、`lk2`、`vbmeta` 或其他分区。

若设备尚未具备 root adb，先完成该机型可用的 root 准备，或使用其他能够明确只写 `recovery` 的通道。此机型的 LK 上 `fastboot boot` 不会按预期临时启动镜像，不要把它作为验证或救砖步骤。

### 4.3 只写 `linuxdata`

先再次确认目标分区和容量：

```sh
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/linuxdata'
```

返回值至少为 `8589901824`。随后写入：

```sh
zstd -dc atom-rootfs-20261224.img.zst | adb shell "su -c 'dd of=/dev/block/by-name/linuxdata bs=4M conv=fsync'"
```

这条属于二进制管道，需在能够保持原始字节的 Linux、WSL 或 MSYS/Git Bash 环境中执行。若对本地管道的二进制完整性没有把握，可先在 Linux 环境解压，再用确定支持二进制传输的工具送入设备。不要通过会转换换行的文本管道传输。

写入后检查：

```sh
adb shell su -c 'sync'
adb shell su -c 'blkid /dev/block/by-name/linuxdata'
```

结果应为 `TYPE="ext4"`。使用所给 rootfs 镜像时，文件系统 UUID 为 `d848e474-8d5b-447b-875e-b1a33d0c8fce`，根目录带 `README-ATOM-ROOTFS.txt`；inode、xattr 等元数据在整块 ext4 镜像写入后保持原样。写入对象只能是 `/dev/block/by-name/linuxdata`，不要写到 `/dev/block/sdc` 之类整盘设备。

当前 2026-12-24 rootfs 解压后为 `8589901824` B，因此 `linuxdata` 至少需要 8 GiB。分区更大时，initramfs 会在挂载后调用 rootfs 自带的 `resize2fs` 尝试扩展到分区末端；已有 8 GiB 分区上该操作为无害的空操作。更小分区需要另制缩小版 rootfs。

### 4.4 首次启动

`boot` 未改动时，正常重启仍进入 Android；要从 `recovery` 启动 Linux，可先尝试在 Android 中执行 `adb reboot recovery`，若未进入则使用该机型已确认的手动 recovery 入口。若出现原厂 recovery 菜单，说明当前 `recovery` 中仍是原厂镜像，需返回第 4.2 节重新核对写入结果。

主线 Linux 首次启动可能持续数十秒。成功时进入 Denial 桌面；随后内核日志可出现：

```text
atom-init: rootfs auto: dev=... part_bytes=...
atom-init: rootfs grow: chroot ... resize2fs ...
atom-init: resize2fs rc=0
```

设备名不强求固定为 `/dev/sdc60`。当前 initramfs 会枚举块分区并只读试挂 ext4，按根目录内容标记识别 rootfs：

- `README-ATOM-ROOTFS.txt`；
- `etc/atom-rootfs-release`；
- 或同时存在 `etc/os-release` 与 `sbin/init`。

优先选择分区名为 `linuxdata` 或卷标为 `linuxdata` / `atom-rootfs` 的分区，但不依赖固定 UUID、盘符、设备名或容量。自行制作的发行版 rootfs 需提供上述任一内容标记。

旧 2026-12-24 的 `recovery-stage31-*.img` 仍使用固定 `root=UUID=...` 查找分区，只能与其配套 rootfs 组合使用；当前推荐的主路径是 2026-12-30 Release 的 `atom-recovery.img`。

## 5. 救援模式与串口

### 5.1 何时进入救援模式

使用带救援功能的 `atom-recovery.img` 启动时，以下情况会进入救援模式：

1. 枚举所有分区后仍找不到符合内容标记的 ext4 rootfs；约等待 60 秒后进入。
2. 找到候选 rootfs，但读写挂载都失败。
3. 内核命令行包含 `atom.rescue=1` 或 `atom.rescue=force`。普通发布镜像不带该参数，此项主要用于验证。

进入后不执行 `switch_root`，屏幕显示：

```text
ATOM RESCUE MODE
rootfs not found
check linuxdata / rootfs partition
USB serial shell: ttyGS0 (CDC ACM)
hardware UART shell: ttyS0
reboot to try again
```

救援模式只在自定义内核和 initramfs 已经启动、但 rootfs 不可用时生效。若卡在引导之前、未进入 recovery，或桌面启动后发生内核 panic / 图形服务崩溃，则属于其他故障层，按第 6 节处理。

### 5.2 连接救援 shell

- **USB CDC ACM**：设备侧端点为 `ttyGS0`，通过 configfs 创建 `atom_rescue` gadget。主机侧串口名称与编号由操作系统动态分配，每次启动可能变化；在主机上选择新出现的串口设备即可。USB CDC 通常不受波特率影响，终端软件常用的 115200 可作为起始设置。
- **硬件 UART**：设备侧为 `ttyS0`，固定 921600 bps、8N1，需要按设备引脚定义自行接出调试串口。

屏幕只显示设备侧稳定端点名，不提供主机端口号。若某个定制镜像没有 `/dev/fb0`，屏幕提示不出现，串口 shell 仍按内核配置工作。

### 5.3 在救援 shell 中只读检查

救援 shell 运行在 initramfs 中，根目录不是 Android 的 `by-name` 目录。先查看分区与日志：

```sh
cat /proc/cmdline
cat /proc/partitions
ls -l /dev/sd* /dev/mmcblk* 2>/dev/null
blkid /dev/sd* /dev/mmcblk* 2>/dev/null
dmesg | tail -n 100
```

再根据输出中的设备名检查目标 ext4：

```sh
mkdir -p /mnt/probe
mount -t ext4 -o ro,noload /dev/sdXN /mnt/probe
ls -la /mnt/probe
umount /mnt/probe
```

`/dev/sdXN` 是占位符，必须用 `blkid` 已确认属于目标设备 `linuxdata` 的实际分区替换。不要在设备名未确认时执行 `mkfs`、`dd` 或格式化。

读回结果后按情况处理：

- 有 ext4，但缺少内容标记：重新写入正确 rootfs，或为自备 rootfs 补齐内容标记。
- 没有可识别的 ext4 或 `blkid` 报错：rootfs 写入不完整或文件系统损坏，回到 Android 后重写 `linuxdata`。
- 完全找不到 `linuxdata`：分区表未成功更新或启动的是旧布局，回到第 3 节核对。
- `dmesg` 显示存储控制器、UFS 或块设备初始化错误：先处理底层存储与引导问题，不要反复写 rootfs。

救援 shell 的用途是定位 rootfs 与分区状态。需要在设备间传输大镜像时，优先回到 Android，通过 `adb` 写入目标分区；Android 未启动时使用 SP Flash Tool。

## 6. 分层救砖

按设备当前仍可进入的层级选择步骤。每一步都先确认目标分区，再执行单个动作；不要在原因未明时连续更换镜像。

### 6.1 正常重启后仍能进入 Android

这是最常见也最容易恢复的状态。由于默认流程保持 `boot` 原厂，只要 Android 本身未损坏，手动正常重启即可回到 Android。

进入 Android 后：

1. 检查 `linuxdata` 是否存在、容量是否至少 `8589901824` B。
2. 若 Linux 启动后进入救援屏，记录显示内容与串口日志，重写 `linuxdata`，或换用校验通过的 `atom-recovery.img`。
3. 若写入 recovery 后读回哈希不一致，重新写入并复验；仍不一致时停止，改用原厂完整固件恢复。
4. 需要回到原厂 recovery 时，只写回原厂 `recovery` 备份或匹配官方 ROM 的 `recovery.img`。

异常重启后，可在具备 root 的 Android 上读取上一次内核日志：

```sh
adb shell su -c 'ls -l /sys/fs/pstore'
adb shell su -c 'cat /sys/fs/pstore/console-ramoops-*'
```

`ramoops` 可能因异常类型或断电而不存在，也可能不完整；它用于定位问题，不作为唯一判据。

### 6.2 能进入救援屏，但 Linux 桌面不启动

按第 5 节连接串口并只读检查。若确认 `linuxdata` 缺失、容量不足、文件系统损坏或缺少 rootfs 内容标记：

1. 正常重启回到 Android；
2. 重新校验 rootfs 文件；
3. 只重写 `linuxdata`；
4. 再次从 recovery 启动。

若 `blkid` 显示 ext4 正常、容量也正确，但救援提示为挂载失败，可能是文件系统损坏、上一次写入中断或 rootfs 与当前内核不匹配。此时不要在原分区上继续试写；保留日志，回到 Android 重新写入完整 rootfs 镜像。已经进入 Denial 后出现桌面或服务崩溃，不属于救援模式范围，按普通系统日志排查。

### 6.3 自定义 recovery 启动失败，但 Android 仍能启动

这只影响 `recovery` 分区。保持 `boot` 不动，在 Android 上用第 4.2 节只重写 `atom-recovery.img`，或恢复原厂 `recovery` 备份。

若需要原厂 recovery，从匹配官方 ROM 中取 `recovery.img`，核对哈希后只写 `/dev/block/by-name/recovery`。不要把其他机型的 recovery、boot 或 vbmeta 写入设备。

### 6.4 分区后 Android 不启动，或 Android 与 recovery 均未启动

此时通过 SP Flash Tool 恢复原厂完整系统：

1. 优先使用与机型、地区版本匹配的原厂完整 fastboot ROM 和 **原始 scatter**。
2. 在工具中确认设备被识别为 UFS，分区尺寸符合原厂布局：`userdata` 为 12 GiB，且没有自定义 `linuxdata`。
3. 使用 **Format All + Download**（或对应全量恢复模式）完成整包恢复。该操作会：
   - 以原厂 scatter 重建 GPT；
   - 删除 `linuxdata`，恢复原厂分区布局；
   - 清空 Android 数据；
   - 重写 `recovery`、`boot` 等原厂分区。
4. 完成后先验证 Android 可以正常启动。

如果设备连接后能被 SP Flash Tool 识别为下载模式，通常可按上述流程恢复。若工具未识别设备、鉴权步骤失败或设备只在特定时序下进入下载模式，按该机型已验证的 MTK 下载模式入口与工具版本处理；这些差异取决于 preloader / BROM 状态和工具版本，本手册不提供未经核实的固定按键组合。

若设备在多种已确认的下载模式入口下仍未被电脑识别，可能涉及 preloader、引导链或硬件级故障，超出仅靠分区与镜像恢复的范围，应停止反复通电尝试并交由具备该机型维修条件的人员处理。

### 6.5 回到 Android 后需要重试

先用原厂线刷包恢复完整 Android 与原始 GPT，确认能正常启动并完成账号、网络等基本检查，再重新按第 2～4 节完整执行：

1. 重新备份设备的 GPT 与板级分区；
2. 核对 scatter 哈希与 UFS 段；
3. 全量重分区并确认 Android 可启动；
4. 写入 rootfs 与 `atom-recovery.img`。

不要在分区表已经异常的状态下叠加新的 scatter 或重复写 rootfs；先回到可验证的原厂基线，再定位失败步骤。

## 7. 回滚到原厂状态

### 7.1 只恢复原厂 recovery

若只需停止从 `recovery` 启动 Linux，但保留现有分区布局：

```sh
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/recovery'
```

确认结果为 `134217728` 后，只写回原厂 `recovery` 备份，或匹配官方 ROM 中的 `recovery.img`。写入后读回 SHA-256。`boot` 未改动时无需触碰；不要通过重锁 Bootloader 的方式“回滚”。

### 7.2 恢复原厂分区布局

按第 6.4 节用原厂完整 ROM 和原始 scatter 完成全量恢复。完成后：

- `linuxdata` 不再存在；
- `userdata` 恢复为原厂 12 GiB；
- `boot`、`recovery`、`vbmeta` 等分区恢复为原厂包内容；
- Android 用户数据被清空。

检查示例：

```sh
adb shell su -c 'ls -l /dev/block/by-name/linuxdata'
adb shell su -c 'blockdev --getsize64 /dev/block/by-name/userdata'
```

第一条应报告不存在，第二条应返回原厂 `userdata` 大小。

### 7.3 启动链与板级数据

- 原厂恢复只使用设备自己的备份或匹配原厂完整包；`nvram`、`nvdata`、`persist`、`proinfo` 等板级数据不跨设备复制。
- `boot` 在本手册流程中从未改写。只有此前确实写过 `boot` 的设备，才需要从自己的原厂备份或匹配官方 ROM 恢复它。
- 不要手工修改 GPT 扇区，不要单独写 `preloader`、`lk`、`lk2`、`misc`、`pgpt`、`sgpt` 或 `flashinfo`；完整原厂包与匹配工具会按自己的一套流程处理这些区域。

## 8. 禁止项与常见错误

以下操作容易把可恢复问题变成更难处理的故障：

1. 未完成备份或未准备原厂线刷包就执行重分区。
2. 把 EMMC 模板误当成目标设备的 UFS 布局，或使用其他机型、其他版本的 scatter。
3. 用 `Download Only` 局部刷写后，假定 GPT 已经更新。
4. 把 `atom-boot-UNTESTED.img`、`Image.gz`、DTB 或 `atom-rootfs-...img.zst` 写入 `recovery`。
5. 将 rootfs 或 recovery 写到整盘设备、错误分区或大小不足的 `linuxdata`。
6. 同时刷写 `recovery` 与 `boot`，或在默认流程中改动 `boot`。
7. 在写入过程中断电、拔线或强制重启。
8. 写入后不读回校验就重启。
9. 使用其他设备的 NVRAM、nvdata、persist、proinfo 或启动链备份。
10. 在镜像未验证或 Bootloader 已修改的情况下重新锁定 Bootloader。

## 9. 速查表

| 现象 | 优先检查 | 恢复动作 |
|---|---|---|
| Android 正常，Linux 首次启动失败 | `linuxdata` 名称、大小、`blkid`，recovery 读回哈希 | 回到 Android，修正 rootfs 或重写 recovery |
| 启动后屏幕显示 `ATOM RESCUE MODE` | rootfs 内容标记、文件系统、挂载日志 | 连接串口只读检查，回到 Android 重写 `linuxdata` |
| 进入原厂 recovery 菜单 | 当前 `recovery` 是否仍为原厂镜像 | 重新核对并写入 `atom-recovery.img` |
| 自定义 recovery 启动失败，Android 正常 | recovery 分区与镜像哈希 | 只重写原厂或已验证的自定义 recovery |
| 分区后 Android 不启动 | GPT、`userdata`、`linuxdata`、原厂包是否匹配 | SP Flash Tool + 原厂 ROM/原始 scatter 全量恢复 |
| Android 与 recovery 均未启动，可进入下载模式 | 工具识别、UFS 布局 | SP Flash Tool 全量恢复原厂布局与系统 |
| 设备不再被下载工具识别 | preloader / BROM 状态、USB 与按键入口 | 停止反复通电，按该机型硬件级恢复方式处理 |

## 10. 相关文档

- [`tools/atom-boot/README.md`](../tools/atom-boot/README.md)：initramfs 自动发现、救援工具与镜像打包实现说明。
- [`docs/STATUS.md`](STATUS.md)：当前默认路线、实机验证范围与未完成项。
- [`AGENTS.md`](../AGENTS.md)：项目长期工程约束与设备操作纪律。
