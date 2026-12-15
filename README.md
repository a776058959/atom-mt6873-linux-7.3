# atom-mt6873-linux-7.3

Redmi 10X 5G（代号 atom，天玑 820 / MT6873，软件标识 MT6875）主线 Linux **7.3.8** 移植工作区。

上一代 6.18.59 的完整移植记录在 [atom-mt6873-mainline-linux](https://github.com/a776058959/atom-mt6873-mainline-linux)。

## 现状（2026-12-15 晚）

- 基线：Linux **7.3.8**（kernel.org，sha256 `92e118f3…2eec`）
- 已进树补丁：**75 个**（59 个原样/连锁应用 + 16 个手工重定位到 7.3.8）
- CI 编译：**`Image.gz` + `mt6873-usb.dtb` 通过，C 编译零告警**（run 49531778154）
- **尚未上机启动验证**

### 边界

- **CPU 调频 / GPU(MFG+Panfrost) / 触控** 旧补丁（v6.18 的 0056–0064、0091–0092、0093、0096–0100，共 17 个）**不带，以后重写**
- 剩 5 个补丁（0024 0043 0047 0065 纯调试日志 / 0070 i2c6 时钟）**暂缓**，等实机测试按实际需要再处理

## 目录

```
patches/    32 个补丁，按文件名顺序 git apply
dts/        mt6873-atom-usb.dts（正式设备树）
configs/    atom-ufs-drivers.config 等合并配置
docs/       PATCH-STATUS.md —— 补丁清单、冲突清单、遗留 DTC 告警
.github/workflows/build.yml  CI：拉 7.3.8 → 应用补丁 → defconfig → 编 Image.gz + dtb
```

## 构建（CI）

推送或手动触发 `Build 7.3.8 compile check` 即可。CI 会：

1. 下载 `linux-7.3.8.tar.xz` 并校验 sha256
2. 对 `patches/*.patch` 逐个 `git apply --whitespace=error`
3. 安装设备树，把它加进 dts Makefile
4. `defconfig` + `merge_config.sh atom-ufs-drivers.config` + `olddefconfig`
5. `make Image.gz mediatek/mt6873-atom-usb.dtb`，并把任何 `warning:`/`error:` 当失败

## 已知告警

DTC 输出 4 条告警（不是补丁代码问题，是 DTS 写法）：

- `interrupts_property: /dvfsrc@10012000:#interrupt-cells: size is (12), expected multiple of 16`
- `unit_address_format`：`/mcupm@0C540000`、`/cpupm-sysram@0011b000`、`/dvfsp@0011bc00` 前导 0

详见 `docs/PATCH-STATUS.md`。
