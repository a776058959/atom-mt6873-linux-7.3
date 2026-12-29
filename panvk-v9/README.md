# PanVK v9 用户态驱动：随 Atom 内核构建链可选交付

本目录把私有 PanVK v9（Mali-G57 v9，Mesa 26.3.0-devel 参考树）接入内核仓库的可选构建链。
**它是用户态 Vulkan ICD（`libvulkan_panvk_v9.so`），不编进内核 `Image` 或 `vmlinux`**；内核侧仍只是 Panfrost DRM（含 Stage31 `mfg1` 总线保护），本接入不修改任何内核代码、电压/PLL/复位或电源策略。

## 产出

- `atom-panvk-v9-userspace-<run>-<attempt>` 工件：`atom-panvk-v9-<version>-arm64.tar.zst`（驱动包）、`atom-panvk-v9-overlay-<version>.tar.zst`（rootfs overlay）、`panvk-v9-manifest.json`、构建日志与 `SHA256SUMS.txt`。
- `atom-release-<run>-<attempt>` 工件：仅在手动 `workflow_dispatch` 触发 `release-bundle` 时生成，包含同次内核 `Image.gz`、`mt6875-atom-usb.dtb`、用户态 PanVK 驱动包/overlay 与 `RELEASE-MANIFEST.json`；日常 push/PR 只构建内核与探针。
- `tools/panvk-v9/pack-recovery-avb.js`：把新 `Image.gz` + DTB 封装成 128 MiB recovery（AVB 元数据取自预先验证可启动的模板；模板与 `mini-initramfs.cpio.gz` 不放进 git）。已用 Stage31 输入回放，输出与 `recovery-native7.3-stage31-mfg1-bus-protect.img` 哈希 `b6bd417b…96c83d` 一致。

## 构建输入（全部锁定并校验 SHA-256）

见 `inputs.lock.env` 与 `inputs/`：

| 输入 | 固定值 |
|---|---|
| Mesa 参考树 | `funnymdzz/mesa@feeadb5f55f4ba14a5c5ddc84ba20177e419cffb`（源码 tarball SHA-256 `6c8270c9…a3c93`） |
| v9 前端基线补丁 | `Noysz/panvk-g99-jm@8dac76fee309d64f666b2298e55d05ae75e215e1` 的 `0001-base-upstream-rebase-52a7497a.patch`，已 LF 规范化并 vendored（SHA-256 `4a83248a…ec23c`） |
| `panvk_vX_gpu_queue.c` 覆盖 | 来自同一 Mesa commit 的原文件，vendored（SHA-256 `9a0aac3b…36703`） |
| `v9-drm-physical-device.patch` | 把 arch 9 接入 DRM 枚举分支（SHA-256 `a327002a…a636e`） |
| `v9-drm-tiler-no-mmap.patch` | 恢复 v9 tiler_heap 的 `NO_MMAP`（SHA-256 `798d1f5e…f3949`） |
| `v9-system-icd-gate.patch` | 仅对 DRM 路径 arch 9 去掉 `PAN_I_WANT_A_BROKEN_VULKAN_DRIVER` 环境门控（SHA-256 `41f52b4b…2948d`）；其它架构与 Android/kbase 路径保持原门控 |
| `v9-unique-soname.patch` | 共享库目标名改为 `vulkan_panvk_v9`，让链接器原生写入唯一 `DT_SONAME`（SHA-256 `29cb9531…a535`），避免与系统 Mesa 的 `libvulkan_panfrost.so` 冲突 |

构建参数与原实验 `build-panvk-v9-wayland.yml` 相同：`meson==1.12.0`、`debugoptimized`、`-Dvulkan-drivers=panfrost -Dplatforms=wayland -Dpanfrost-kmds=panfrost,panthor` 等。

## 系统安装布局（发行版无关的标准 Vulkan ICD）

overlay 只写入以下新路径，不覆盖系统 Mesa / OpenGL / 既有 Vulkan ICD：

```text
/usr/lib/atom-panvk-v9/libvulkan_panvk_v9.so      # 0755，约 148 MB，debugoptimized，DT_SONAME 同名
/usr/share/vulkan/icd.d/atom-panvk-v9.json          # 唯一文件名；api_version 1.3.0
/usr/share/doc/atom-panvk-v9/manifest.json          # 版本、来源提交、补丁/文件 SHA-256
/usr/share/doc/atom-panvk-v9/SHA256SUMS
```

Vulkan loader 默认扫描 `/usr/share/vulkan/icd.d/`，因此正常应用无需设置 `PAN_I_WANT_A_BROKEN_VULKAN_DRIVER`、`VK_DRIVER_FILES` 或 `VK_ICD_FILENAMES`。系统 Mesa 已有的旧 PanVK ICD 对 G57 会在枚举阶段返回 `VK_ERROR_INCOMPATIBLE_DRIVER` 并被 loader 跳过。候选库必须使用独立的 `DT_SONAME=libvulkan_panvk_v9.so`；若沿用系统 Mesa 的 SONAME，动态链接器会把系统 `panfrost_icd.json` 的相对名解析到已加载候选，同一驱动被注册两次并出现两个相同 GPU。系统 `/usr/lib/libvulkan_panfrost.so` 与 `panfrost_icd.json` 始终不改。

Rollback：删除 `/usr/share/vulkan/icd.d/atom-panvk-v9.json`（可再移除 `/usr/lib/atom-panvk-v9` 与 `/usr/share/doc/atom-panvk-v9`）。

## 更新 rootfs

1. 已解包的 rootfs 树（root 权限，保留属主/模式）：

   ```sh
   sudo tools/panvk-v9/apply-overlay-to-rootfs.sh /path/to/unpacked-rootfs \
         atom-panvk-v9-overlay-20261225-r1.tar.zst
   ```

2. 从脱敏基础 ext4 镜像生成新版（Linux + root + loop，先复制副本，基础镜像保持不变）：

   ```sh
   sudo tools/panvk-v9/inject-overlay-into-image.sh \
         atom-rootfs-20261224.img.zst atom-panvk-v9-overlay-20261225-r1.tar.zst \
        atom-rootfs-20261224-with-panvk-v9.img
   ```

   脚本会用 `e2fsck -fn` 检查输出镜像并打印 SHA-256；再用 zstd 封装为 `.img.zst`/`.tar.zst` 发布，并更新 `SHA256SUMS.txt`。

3. 本地组合 recovery（可选）：用预先验证可启动的模板与迷你 initramfs：

   ```sh
   node tools/panvk-v9/pack-recovery-avb.js \
        <stage10c-template.img> <ci/Image.gz> <ci/dts/mediatek/mt6875-atom-usb.dtb> \
        <mini-initramfs.cpio.gz> recovery-with-panvk.img
   ```

## 验收判据（候选标记：`candidate_pending_device_validation`）

新二进制因去掉 arch9 环境门控并改为唯一 SONAME，哈希与已验证的 `354fbe26…b7bc` 不同，**必须重新实机验收后才能作为系统默认发布**：

1. 清空 `PAN_I_WANT_A_BROKEN_VULKAN_DRIVER`、`VK_DRIVER_FILES`、`VK_ICD_FILENAMES` 后运行 `vulkaninfo --summary`：退出 0，只列出 **1 个** `Mali-G57 MC5`、`DRIVER_ID_MESA_PANVK`，且只有一次 PanVK 启动 warning。
2. `vk_v9_smoke`：`SMOKE_ALL_PASS`（compute 64/64、像素 4096/4096）。
3. `vkcube --wsi wayland --width 480 --height 480`：可见旋转窗口，30 秒 `WSI_RC=124`；180 秒 `SOAK_RC=124`、错误关键字增量 0、无 `gpu sched timeout`/`AS_ACTIVE`/`reset failed`/panic/Oops/`VK_ERROR` 新增。另做正常帧数退出对照，区分渲染缺陷与 timeout 终止竞态。
4. 系统 OpenGL/Denial 桌面正常（未覆盖系统 Mesa 文件，可对比改动前哈希）。
5. 失败则只保留候选包与日志，回退旧 `/opt/atom-panvk-v9` 私有 ICD；不推广为默认。

## 后续版本更新

- 改 PanVK 源码/补丁：更新 `panvk-v9/VERSION`，替换 `inputs/` 与 `inputs.lock.env` 的哈希；构建会先验 SHA-256 再打补丁。
- 改 rootfs：重新运行 `inject-overlay-into-image.sh` 产出带当前驱动的新版镜像；不原地改写已交付的基础 rootfs。
- 本仓库只负责构建与打包链；实机启动、刷机与对外发包仍由后续步骤人工确认后进行。
