# Linux 7.3.8 补丁状态

> **历史快照（2026-12-15 早期 bring-up）**：本页的补丁数、编译状态与“尚未上机”等结论只代表当日阶段，不代表当前 `main`。当前验收状态见 [STATUS.md](STATUS.md) 与根 [README.md](../README.md)。

基线：`src/linux-7.3.8`（git 8ac032a0c pristine → d1d713ba2）
状态时间：2026-12-15

## 决策：先只带「确认没问题」的子系统

CPU / GPU / 触控 三块的旧补丁**留给以后重写**，这次不迁：

| 类别 | 补丁 | 备注 |
|---|---|---|
| CPU 调频 | 0096–0100 | 6.18 上八条路全部失败的实验代码，重写 |
| GPU / MFG | 0056–0064, 0093 | MFG 时钟链 + Panfrost + 调试 |
| 触控 | 0091–0092 | FT3518 驱动 + EINT flow handler |

其余 80 个进入本次候选。

## 已应用：32 个（原样通过 `git apply --whitespace=error`）

0001 0004 0006 0007 0010 0012 0014 0015 0016 0023 0026 0029 0031
0032 0033 0034 0035 0036 0038 0040 0041 0052 0053 0073 0075 0076
0077 0078 0079 0081 0088 0090

覆盖：UART/UFS/USB/SPI/I2C 时钟与绑定、pinctrl mt6873、Type-C MT6360、
USB MTU3 / T-PHY、disp mutex、SMI / IOMMU main、DSI host、S6E8FC01 面板、
RTC/MT6397 若干、watchdog、ADC 电池、i2c ack 日志等。
变更 44 个文件（含 8 个新文件）。**已编译验证通过（见下）。**

## 待处理：48 个（在 pristine 7.3.8 上 `git apply --check` 冲突）

| 组 | 补丁 |
|---|---|
| 时钟链 | 0002 0003 0008 0009 0013 0020 0021 0051 0054 0055 0070 |
| pinctrl | 0005 |
| PHY/PM | 0011 0017 0018 0019 0022 0024 0027 0028 0074 |
| SoC / mutex | 0025 0039 |
| DRM/显示 | 0030 0037 0042 0043 0044 0045 0047 0065 0072 |
| memory/SMI | 0046 0048 0049 |
| 面板 S6E8FC01 | 0050 0066 0067 0068 0071 0089 |
| RTC/MFD | 0080 0082 0083 0084 0085 0086 0087 |

冲突原因多为 7.3.8 里对应驱动文件上下文变化（mtk 时钟/DRM/pmdomain 改动）。
处理方式：逐个在 7.3.8 源码上手工重定位改动，重新生成 hunk；**不手改 @@ 行数**。

下一步：先看 48 个里哪些是「同一功能链的前置」，优先补齐能编译起步的一批。

## 编译验证（2026-12-15，GitHub Actions）

分支 `ci/v7.3-compile-check`（临时，基于 main 的 `154d46a`）加
`mainline/patches-7.3/`（32 个补丁）+ `.github/workflows/build-7.3-check.yml`。
run 49486910855（另 49486881011 同样成功）。

| 步骤 | 结果 |
|---|---|
| 安装交叉编译器 + 依赖 | success |
| 下载 7.3.8（cdn.kernel.org，sha256 校验） | success |
| 应用 32 个补丁（`git apply --whitespace=error`） | success |
| 安装 }`mt6873-atom-usb.dts` | success |
| defconfig + merge `atom-ufs-drivers.config` + olddefconfig | success |
| `Image.gz` + `mt6873-atom-usb.dtb` 编译 | success |
| 告警门（`grep -Eiq '(^|: )(warning|error):'`） | 通过，0 命中 |

关键 config：`CONFIG_COMMON_CLK_MT6873=y` `CONFIG_DRM_MEDIATEK=y` `CONFIG_DRM_PANFROST=y`
`CONFIG_SCSI_UFS_MEDIATEK=y` `CONFIG_MTK_SMI=y` `CONFIG_MTK_IOMMU=y`。

### 遗留的 DTC 告警（4 条，不影响编译）

```
Warning (interrupts_property): /dvfsrc@10012000:#interrupt-cells: size is (12), expected multiple of 16
Warning (unit_address_format): /cpupm-sysram@0011b000: unit name should not have leading 0s
Warning (unit_address_format): /dvfsp@0011bc00: unit name should not have leading 0s
Warning (unit_address_format): /mcupm@0C540000: unit name should not have leading 0s
```

都是 DTS 写法问题（前导 0、interrupt-cells 大小），不是补丁引入的新代码问题，之后清理 DTS 时一并改。

### 这只证明了什么

- 能编译、无 C 编译告警。**不等于能启动**，也**不等于**这 32 个补丁功能都对。
- 48 个冲突补丁里可能有这批功能真正依赖的前置（比如某些时钟链），上机前要补齐或确认不影响。


## 最终状态（2026-12-15 晚）

- 已进树 75 / 80：59 原样或连锁应用 + 16 手工重定位核心补丁
- CI run 49531778154（job 152497680223）success：75 补丁全部应用、Image.gz + dtb 编译通过、告警门 0 命中
- 重定位补丁导出为 `patches/0101-v7.3-rebased-remaining-core.patch`
- 暂缓（用户裁定：实机上按实际情况再处理）：0024 0043 0047 0065（调试日志）、0070（i2c6 时钟）
- 不含：CPU 调频、GPU/MFG、触控（17 个，以后重写）
