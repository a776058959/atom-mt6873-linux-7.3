# tools/atom-boot — Atom 内核镜像打包与 initramfs

本目录包含 Atom（MT6875 / Redmi 10X 5G）内核镜像的 initramfs init 源码、救援界面工具和镜像打包脚本。内核本身仍由仓库根目录的 Linux 7.3.8 源码构建；本目录不改变内核源码与生产配置。

## 文件

| 文件 | 用途 |
|---|---|
| `init.sh` | initramfs 的 `/init`：rootfs 自动发现、可选在线扩容、救援界面/串口 shell |
| `atom-rescue-fb.c` | 静态救援工具：向 `/dev/fb0` 绘制 ASCII 救援提示（不依赖 fbcon/Wayland） |
| `font8x16.h` | 从 `lib/fonts/font_8x16.c` 提取的 ASCII 8×16 点阵字库（GPL-2.0） |
| `build-initramfs.mjs` | 以已有基础 cpio.gz（busybox + musl）为底，替换 `init` 并加入 `bin/atom-rescue-fb` |
| `pack-image.mjs` | 统一构建 recovery（128 MiB）或 boot（64 MiB）MTK bootimg v2 镜像，保留模板 AVB 元数据 |
| `extract-boot-ramdisk.mjs` | 从 MTK bootimg v2 镜像（如已发布的 `atom-boot-UNTESTED.img`）提取 gzip ramdisk，作为 `build-initramfs.mjs` 的基础 cpio.gz |

## initramfs 行为

- 启动后清理 `misc` 的前 2048 字节 BCB（与原 init 相同，避免异常重启后卡在 recovery）。
- **rootfs 自动发现**：枚举块分区，对 ext4 做只读试挂（`ro,noload`），根目录存在 `README-ATOM-ROOTFS.txt`、`etc/atom-rootfs-release`，或同时存在 `etc/os-release` 与 `sbin/init`（当前 Arch Linux ARM rootfs 即属于后者）即选中；优先 `PARTNAME=linuxdata` 或文件系统 `LABEL=linuxdata`/`atom-rootfs`。BusyBox `blkid` 只用于输出完整探测行并解析 `TYPE="ext4"`/`LABEL="…"`，不依赖 `-o value`。不依赖 UUID、盘符或分区名。
- **分区大小**：不按大小筛选，也不写死容量。挂载 rw 后会把 `/dev /proc /sys` 迁入新根，并在 chroot 内调用 rootfs 自带的 `resize2fs`；文件系统已满时它输出 `Nothing to do!`（rc=0），分区更大时在线扩展（失败只记录 `atom-init:` 日志，不阻断启动）。当前 rootfs 文件系统为 8 GiB，因此分区至少 8 GiB。
- **救援模式**：找不到 rootfs、挂载失败或内核 cmdline 带 `atom.rescue=1` 时，不 switch_root：`atom-rescue-fb` 在 `/dev/fb0` 绘制救援提示（`ATOM RESCUE MODE` 等）；同时在 configfs 创建仅救援期使用的 USB CDC ACM gadget（`atom_rescue`，设备侧为 `/dev/ttyGS0`；主机侧串行端口号由操作系统动态分配，不在镜像或提示中写死），并分别在 `ttyGS0` 与 `ttyS0`（硬件调试 UART）提供可交互 shell；有 `/dev/watchdog` 时启动 busybox `watchdog` 喂狗保持显示。屏幕只提示设备侧名称，不含任何随主机变化的端口名/端口号。
- 正常启动日志 `atom-init: rootfs auto …`、`rootfs grow …` 写入 `/dev/kmsg`。

面向使用者的完整分区、首次安装、串口救援与分层恢复流程见 [`docs/PARTITIONING-AND-RESCUE.md`](../../docs/PARTITIONING-AND-RESCUE.md)。

### 支持的 kernel cmdline 参数

- `atom.rescue=1` / `atom.rescue=force`：跳过 rootfs 发现，强制进入救援模式（用于测试，正常镜像不要携带）。
- 不再需要 `root=UUID=…`；默认 cmdline 不带固定 rootfs UUID。

## 构建与打包

基础 cpio.gz（busybox + musl）、recovery 128 MiB 模板、官方 `boot.img` 64 MiB 模板与 rootfs 镜像不属于仓库，需要本地提供。`atom-rescue-fb` 由 CI 在静态构建步骤中编译并随 `stage15-wifi-probe-*` artifact 上传（不提交二进制）。

```sh
# 1) 重打包 initramfs（base 为含 init 的既有 mini initramfs）
node tools/atom-boot/build-initramfs.mjs base.cpio.gz tools/atom-boot/init.sh atom-rescue-fb atom-initramfs.cpio.gz

# 2) recovery 镜像（模板为 128 MiB 原生 recovery，含 AVB0/AVBf）
node tools/atom-boot/pack-image.mjs recovery recovery-template.img Image.gz mt6875-atom-usb.dtb atom-initramfs.cpio.gz atom-recovery.img

# 3) boot 镜像（模板为官方 V13.0.8.0 boot.img，64 MiB；未实机验证）
node tools/atom-boot/pack-image.mjs boot boot-stock.img Image.gz mt6875-atom-usb.dtb atom-initramfs.cpio.gz atom-boot.img

# 3b) 没有本地基础 initramfs 时，可从上一版 boot 镜像提取 ramdisk 作底再重打包
#     （GitHub Actions 自动发布即这样做；上一版 boot 同时用作保留 AVB 元数据的模板）
node tools/atom-boot/extract-boot-ramdisk.mjs atom-boot-old.img base.cpio.gz
node tools/atom-boot/build-initramfs.mjs base.cpio.gz tools/atom-boot/init.sh atom-rescue-fb atom-initramfs.cpio.gz
node tools/atom-boot/pack-image.mjs boot atom-boot-old.img Image.gz mt6875-atom-usb.dtb atom-initramfs.cpio.gz atom-boot.img

# 4) 强制救援测试镜像（仅用于测试，发版前恢复普通镜像）
node tools/atom-boot/pack-image.mjs recovery recovery-template.img Image.gz mt6875-atom-usb.dtb atom-initramfs.cpio.gz atom-recovery-rescue-test.img --cmdline-extra=atom.rescue=1
```

## 打包器行为与边界

- 默认 cmdline：`bootopt=64S3,32N2,64N2 buildvariant=user androidboot.selinux=permissive nokaslr log_buf_len=8M loglevel=7 oops=panic panic=0 crashkernel=128M rdinit=/init rootfstype=ext4 rootwait rw console=ttyS0,921600n8`（不含 `root=UUID`）；`--cmdline-extra` 可追加参数。
- 从模板末尾 `AVBf` footer 解析 vbmeta 偏移与长度，原样保留 vbmeta 区域和 AVB footer，仅重建 header/kernel/ramdisk/MTK dt table；不重新签名 AVB（与既有 recovery 打包做法一致，适用于解锁设备）。payload 超出 vbmeta 起点会报错退出。
- 模板要求：`ANDROID!` magic、`page_size=2048`、`header_version=2`、末尾有 `AVBf` + `AVB0`；recovery 模板必须 128 MiB，boot 模板必须 64 MiB。地址与 os_version 取自模板。
- 每个输出镜像旁生成 `.txt`，记录模板哈希、payload 长度、cmdline、vbmeta 范围与各段/输出 SHA-256。

## 限制与未测试项

- **boot 版未在实机验证**：仅进行结构校验；发布时文件名和说明必须标注 `UNTESTED`。当前设备流程仍只写 `recovery`。
- 自动发现按 rootfs 内容标记识别，不识别没有标记的普通 ext4。
- 当前 rootfs 为 8 GiB ext4 镜像；想使用更小分区需要另行重建并缩小 rootfs 镜像（本轮未做）。更大分区的扩容依赖 rootfs 内的 `resize2fs`。
- 扩容通过 chroot 调用 rootfs 自带工具；rootfs 缺少 `resize2fs` 时仅记录警告并继续启动。
- 救援界面仅绘制英文 ASCII；交互 shell 走 USB CDC ACM `ttyGS0`（依赖 `CONFIG_USB_CONFIGFS_ACM` 与 UDC，主机侧串行端口由系统动态分配，USB 传输不依赖波特率，常见终端 115200 可连）或硬件 UART `ttyS0`（cmdline `console=ttyS0,921600n8` 固定为 921600 bps、8N1；硬件 UART 需要自行接出调试串口，主机侧同样动态枚举）。若某镜像缺少 `/dev/fb0`，救援界面无法显示，仅剩串口 shell/日志。
