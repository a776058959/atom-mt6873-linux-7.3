# Atom MT6875 主线设备树与原厂 vendor DT 缺口分析

状态日期：2026-12-30

本文是对照快照与工程可行性分析，不是功能状态的唯一真源；当前默认路线、实测边界与未完成项以 [`STATUS.md`](STATUS.md) 为准。本文记录三件事：主线 `mainline-7.3.8` 设备树与原厂 vendor DT 的差异、原厂有但主线没有的节点、以及“先加上但不启用（`status = "disabled"`）”是否可行。

## 1. 对照范围与结论摘要

对照对象：

- 原厂来源：官方 V13.0.8.0 提取的 `vendor-base.dts`（6887 行）、`vendor-overlay-0.dts`（3131 行）、`ofrp-dtbo.dts`（3375 行）；overlay 之间内容高度相似，并包含同一机型不同物料的变体。
- 主线来源：[`mt6875.dtsi`](../arch/arm64/boot/dts/mediatek/mt6875.dtsi) 与 [`mt6875-atom-usb.dts`](../arch/arm64/boot/dts/mediatek/mt6875-atom-usb.dts)。
- 规模粗数：`vendor-base.dts` 约 532 个根节点（其中约 380 个带地址节点）、约 552 个 `compatible` 字符串；主线两个文件合计约 69 个带地址节点、74 个 `compatible` 字符串（按脚本字面统计，仅用于说明范围，不代表全部都需要搬）。

结论摘要：

1. 主线 DTS 是面向**已适配功能**裁剪的最小集，不是原厂 vendor DT 的完整翻译；基础 CPU/GPU/Wi-Fi/音频输出/显示/触控/UFS/USB 外设模式均可用。
2. 已适配功能里仍有缺口（见第 2 节），其中热管理、电量计/充电策略最关键；USB Host 已按主线绑定补齐 DTS（USB2 High-Speed Host 枚举与 host↔device 角色往返已实机验证）。
3. 相机/ISP、基带、SCP/SSPM/ADSP、多媒体/AI、传感器/指纹/NFC/马达等属于**整块未适配硬件**（见第 3 节），缺少节点是结果，不是单纯漏写 DTS。
4. `status = "disabled"` 节点不会被正常 platform 驱动 probe，但**不能因此把原厂 DTS 整段复制进主线**（见第 5 节）；当前仍不向默认 DTS 批量添加 disabled vendor 节点。USB Host 是按主线绑定新增并启用的正常节点，不是 disabled 参考节点。

## 2. 已适配功能中仍缺的节点

| 模块 | 原厂有、主线缺的节点 / 属性 | 主线现状与影响 |
|---|---|---|
| 热管理 | `therm_ctrl@1100b000`、`thermal-sensor1/2/3/6`（`mtboard-thermistor*`，引用 MT6359 AUXADC 通道） | 主线完全没有这些节点，也没有 `thermal-zones`/cooling 配置。原厂 DTS 本身也没有 `thermal-zones`（至少上述三个 vendor 文件都没有），只有控制器与热敏节点；主线有 `mt6359_adc` 电池温度通道，但未接热管理。对应 CPU 结温热保护未实现 |
| 电量计 / 充电管理 | `mt6359_gauge`、`gauge_timer`、`battery`（`bat_gm30` 整套电池曲线/参数）、`mt_charger`、`lk_charger`、`charger`（`SwitchCharging2`）、`pd_adapter`、`rt-pd-manager` | 主线只有 `adc-battery`（MT6360 ADC 的 VBAT/IBAT + MT6359 AUXADC 温度）、`mt6360_charger` 与 `mt6360-tcpc`；没有电量计、完整充电策略和高压 PD 管理。5 V/2 A 固定 PDO 已实机协商成功；`usb-pd-input-limit` 分支（`5984c48a3`）由 `mt6360_charger` 按 TCPM `current_max` 联动 AICR，已实机验证 2 A 输入上限生效、拔掉回落 500 mA、重插恢复 2 A；电池充电电流原先受 ICHG 硬件默认 500 mA 限制。实验分支 `charger-ichg-2a`（**未合入默认、等待用户确认**）从 `monitored-battery` 的 `battery_profile` 读取 2 A 写入 ICHG，已实机验证 56% 电量下 `constant_charge_current=2000 mA`、电池充电 1.6–1.8 A、温度 28.9–32.1°C、充电宝 5.1 V/2 A；CV/IEOC 仍为硬件默认，软件 JEITA/动态温控、9 V+ 与私有快充（`SwitchCharging2`/PE/PPS 等）仍未实现。实验分支 `charger-fastcharge`（**未合入默认、待实机验证**）在 `&atom_i2c9` 新增 `xmusb350-charger@35` 与 `bq2597x-standalone@66` 只读探测节点（两驱动以 `xm,read-only-probe`/`ti,read-only-probe` 门控全部寄存器写/固件/复位，vendor charger 核心不启用），i2c9 补 SCL9/SDA9=GPIO120/121 pinctrl；此为本节上述缺口的受控起步 |
| USB Host | `usb3@11200000`、`usb_xhci@11200000`、`extcon_usb`、`usb_boost_manager`、`ssusb_ip_sleep` | `mainline-7.3.8` 已按主线绑定补齐 USB2 High-Speed Host DTS：`mtu3` 改 OTG 并配置 `usb-role-switch`/默认 peripheral 与 `vbus-supply`；`mt6875.dtsi` 增加 `atom_xhci`（`mediatek,mt6873-xhci` 回退 `mediatek,mtk-xhci`，GIC_SPI 0x61，SSUSB/XHCI 时钟与 USBPLL），板级启用；`mt6360-tcpc` connector 补 `power-role`/`data-role`/`try-power-role`、`typec-power-opmode` 及 graph。USB2 High-Speed Host 枚举与 host→device→host 往返已实机验证（USB3.0 U 盘回落到 480 Mbps 枚举为 usb-storage，两轮插拔 xHCI 正常卸载/重注册）。本机 USB-C 仅 USB 2.0，U3 redriver/`usb_c_pinctrl` 不适用；`usb_boost_manager` 的 atom DT `boost_period=0`，仅其 OTG 1.1 A 限流由 `mt6360_charger` 的 current-limit 调节 + DT `regulator-max-microamp` 对齐（随测试镜像完成 OTG 枚举，未直接回读 OC 寄存器）；`ssusb_ip_sleep` 未移植；5 V 固定 PDO PD 已随 `dt/usb-host-otg` 测试镜像实机协商成功（5 V/2 A），该分支待合并；9 V+ 快充策略未做 |
| MT6360 / MT6359 扩展 | `mt6360_pmu_dts`（fled、rgbled、完整 chg）、`mt6360_pmic_dts`（BUCK1/BUCK2 等）、`mt6360_ldo_dts`（其余 LDO）；MT6359 的摄像头/指纹等专用 LDO | 主线 `mt6360` 只有 `adc`、单个 `ldo2`（触控 VTP）、`charger`、`tcpc` 四类子节点；MT6359 只保留当前用到的 regulator 子集。缺的多数是外设供电/闪光灯/指示灯节点，只在对应功能需要时才补 |
| 显示扩展链路 | `disp_ovl0_2l`、`disp_rsz0`、`disp_color0`、`disp_ccorr0`、`disp_aal0`、`disp_gamma0`、`disp_postmask0`、`disp_dither0`、`disp_dsc_wrap`、`disp_wdma0`、`disp_ufbc_wdma0`、`disp_ovl2_2l`、`disp_rdma4`、`dpi0`、`disp_pwm0`、整套 MDP（`mdp_*@1f…`）以及 `pwmleds`/`disp_leds` | 主线只保留 OVL0 → RDMA0 → MIPI-TX → DSI + 面板的最小链路（以及显示 SMI/IOMMU）。基础显示与亮度路径可用，但硬件缩放/颜色/后处理、MDP、DPI、PWM 等节点没有搬 |
| 音频 DSP / 蓝牙音频 | `snd_audio_dsp`、`audio_sram@11212000`、`mtk-btcvsd-snd@18050000`、`mt_soc_playback_offload` | 主线只有 AFE + MT6359 + CS35L41 的 ASP 输出链路；DSP、音频 SRAM、BT CVSD/offload 节点没有。当前 ASP 路线不依赖它们，不代表补节点即可出声或修 DSP |
| 厂商 CPU/GPU 治理 | `dvfsp@0011bc00`、`dvfsp@10227000`、`dvfsrc@10012000`、`qos@0011bb00`、`mcusys-ctrl@0c53a000`、`gpufreq`、`ged`、`mali_dvfs_hint@13fbb000`、`g3d_secure_reg@13fbc000`、`g3d_testbench@13fbd000`、`g3d_config@13fbf000`、`eem_fsm`/`eemgpu_fsm` | 主线 CPU 调频用 `clk-mt6875-mcucfg` + `mediatek-cpufreq`，GPU 用 Panfrost devfreq + OPP；没有搬厂商的 DVFSRC/QoS/thermal/安全治理节点。基础调频不缺，但厂商限频、热联动、GPU hint 等没有 |

补充说明：

- 原厂 overlay 里有两套以上触控变体（`goodix,gt9896s`、`goodix,gt9886`、`focaltech@38`）。本机触控走 FocalTech FT3518 + `edt-ft5x06`，其他变体不属于“本机缺项”。
- I2C 控制器 0–11 在 `mt6875.dtsi` 中都有定义，但板级 DTS 只启用 I2C0 / I2C5 / I2C6；其余总线与器件没有启用。

## 3. 整块未适配的硬件

以下节点在主线 DTS 中都没有对应实现；它们属于尚未移植的子系统，不是 DTS 漏写几行的问题。

- **相机 / ISP**：`camsys@1a000000`、`camsys_rawa/b/c`、`seninf1..8`、`seninf_top`、`cam1/2/3` 及其 `_inner`、`camsv1..8`、`imgsys_config@15020000`、`imgsys2_config@15820000`、`dip_a0..a11`、`dip_b0..b11`、`mfb`、`wpe_a/b`、`ipesys_config@1b000000`、`fdvt`、`fe`、`rsc`、`depth`、`kd_camera_hw1`、`camera_af_hw_node`、`flashlights_mt6360`，以及 overlay 中的 camera sensor/EEPROM 节点。
- **基带 / 蜂窝**：`mddriver`、`ap_ccif0..5`、`md_ccif0..5`、`md2md_md1_ccif0`、`md2md_md2_ccif0`、`md_auxadc`、`radio_md_cfg`、`modem_temp_share@10018000`、`infra_md@1021d000`、`apcldmain/misc/out`、`mdcldmain`、`dpmaif@10014000` 等。
- **协处理器 / 固件**：`scp@10700000`、`scp_adsp@10720000`、`sspm@10400000`、`adsp_common@10800000`、`adsp_core0@10820000`、`adsp_core1@10850000`、`tinsys@10500000`。主线里只有 `lk_handoff_shims` 下 `scp`/`adsp-common` 兼容名占位，以及 `mcupm@0c540000`；它们不是这些子系统的真实驱动节点。
- **多媒体 / AI**：`vdec@16000000`、`vdec_gcon`、`vdec_soc_gcon`、`venc@17000000`、`venc_gcon`、`venc@17020000`、`jpgenc@17030000`、`vcu@16000000`、`vpu_core0/1`、`apu0@19030000`、`apu1@19031000`、`apu_vcore`、`apu_conn`、`apu_mdla0`、`mdla`、`apusys_mnoc`、`apusys_reviser`、`apusys_devapc`、`apusys_power`、`edma0` 等，以及对应的 SMI LARB / M4U 组。
- **传感器 / 指纹 / NFC / 马达**：overlay 的 `aw8624_haptic@5a`（线性马达）、`fingerprint@0`（`goodix,goodix-fp`）、`nfc@08`、`irq_nfc` 等。原厂 `vendor-base.dts` 的 `gyro`、`als` 只有 phandle 占位，没有实际驱动属性，不能当完整的传感器节点。`accdet`、`smart_pa` 也只保留标签。
- **外设总线 / 存储扩展**：`spi0..7`（vendor 有 8 个 SPI 控制器节点）、`serial@11003000`（UART1）、`msdc@11f60000`（8-bit、non-removable，eMMC 侧）、`msdc@11f70000`（4-bit、带 `cd-gpios`，SD 卡）、`msdc0_top`/`msdc1_top`/`msdcsys_top`、`pwm@10048000`、`irtx_pwm`、`pwmleds`。主线没有 SPI/MSDC/PWM 控制器节点，只有 `serial@11002000`（UART0）。
- **蓝牙 / GPS**：主线有 `btif@1100c000`、`consys@18002000`、`wifi@18000000` 用于 Wi-Fi，但没有 vendor 的 `bt@00000000` 节点、BT/GPS 驱动适配和 `mtk-btcvsd-snd`；overlay 中的 GPS LNA pin 组也没有搬。蓝牙与 GPS 当前未启用。

## 4. 原厂有但不应照搬 / 不属于缺口的内容

- **reserved-memory 的差异**：原厂有 9 块——`reserve-memory-ssmr`、`zmc-default`、`ion-carveout-heap`、`reserve-memory-sspm_share`、`reserve-memory-adsp_share`、`reserve-memory-scp_share`、`reserve-memory-mcupm_share`、`consys-reserve-memory`、`wifi-reserve-memory`；主线板级只保留 `consys-reserved`（4 MiB）与 `wifi-reserved`（6 MiB）。其余块依赖尚未移植的固件/allocator，或由 LK 创建 mblock，不能在主线随意声明（DTS 注释也说明 LK 会对重叠范围报错）。
- **厂商专用的安全/调试/DRAM/EMI 节点**：`trusty`/`utos`/`mobicore`/`nebula`、`dfd`/`dbg_*`/`bus_tracer`、`devapc*`、`emimpu`/`emichn`、`dramc*`、`bcrm*`、`qos`、`infra_*`、`mbist*`、`sramrom` 等；这些不是当前主线功能依赖，也不建议为了“对齐节点数”而整批加入。
- **完整时钟/复位/pinctrl 表**：主线只保留当前已用到的 gate/mux 与 pin group；vendor 的完整 `topckgen`/`infracfg`/`iocfg_*` 与所有外设 pin 组未搬，需要随对应驱动逐个补。
- **厂商显示/GPU 块**：vendor 的 `mtkfb`、整套 `disp_*`/`mdp_*`、`mali@13000000` + `gpufreq`/`ged` 是厂商驱动栈；主线用 MediaTek DRM 最小子集与 Panfrost。基础功能不依赖这些厂商块。
- **overlay 变体**：`goodix,gt9896s`/`gt9886`、`focaltech@38` 属于不同触控物料；本机使用 FT3518，不把 Goodix 变体算作缺失。
- **overlay 的 `__symbols__`、`atag,videolfb-*`、`led@*`、`xiaomi_touch`、各种 `mrdump`/`simtray`/充电算法参数**属于厂商原有 Android 框架或产线配置，不是主线设备树的缺项。

## 5. “先加上但不启用”的可行性分析

### 5.1 `status = "disabled"` 的内核行为

- 正常的 platform 设备创建入口 `of_platform_device_create_pdata()`（`drivers/of/platform.c`）会先调用 `of_device_is_available()`；`status` 为 `"disabled"` 的节点会被跳过，不创建 platform device，也就不会调用驱动 probe。
- `__of_device_is_available()`（`drivers/of/base.c`）的规则是：没有 `status` 属性视为可用；只有 `"okay"` / `"ok"` 视为可用；`"disabled"` 不可用。
- `/reserved-memory` 扫描 `fdt_scan_reserved_mem()`（`drivers/of/of_reserved_mem.c`）也会跳过 `!of_fdt_device_is_available()` 的子节点，因此 disabled 的 reserved-memory 子节点不会被保留内存。
- 结论：**在 DT 能通过编译、依赖都能解析的前提下，disabled 节点一般不会被驱动 probe，不会产生 probe 错误。**

### 5.2 不能直接把 vendor DTS 整段粘贴进主线

1. **phandle 形式不同**：反编译的 vendor DTS 使用数值 phandle（例如 `<0x4a 0x39>`、`<0x57 0x00>`），overlay 里还有 `target = <0xffffffff>`；主线 DTS 使用 label 引用。直接粘贴无法编译，必须先换成主线符号引用。
2. **依赖缺失**：vendor 节点引用大量 mainline 中不存在的 clock/reset/power-domain/regulator/IOMMU/pinctrl/中断控制器节点或 dt-bindings 索引；缺少 label 或 clock ID 会直接 DTC 编译失败。若删掉这些属性凑编译，得到的已不是忠实的硬件描述，后续也不能“改 status 就启用”。
3. **单元地址/节点名冲突**：同一父节点下不能出现重复单元地址；同名节点会被 dtc 合并或报错。新增节点要避免覆盖现有启用的节点。
4. **overlay 变体**：vendor overlay 的部分 fragment 依赖 `__fixups__` 的 label；把多个变体同时加进主线没有意义。

### 5.3 disabled 并非“绝对零影响”

- `of_find_compatible_node()`（`drivers/of/base.c`）按 compatible 遍历节点时不检查 `status`；内核中约 128 个文件（`drivers/`、`sound/`）使用该接口。如果新增 disabled 节点的 compatible 与某个驱动的全局查找撞上，驱动可能仍然拿到这个节点，产生不可预期行为。不要给 disabled 节点复用活跃驱动的 compatible，新增专用前缀并逐项核对。
- 不要把测试节点放进 `/cpus`、`/memory`、`/chosen`、`/aliases`、中断控制器等启动早期会被解析的核心节点；应放在普通 SoC 总线下的独立节点。
- **LK 的 stock DTBO 会无条件套 overlay**：`mt6875-atom-usb.dts` 里专门做了 `lk_overlay_targets` 占位标签（`charger`、`consys`、`dsi0`、`dispsys_config`、`touch`、`xiaomi_touch` 等）让 vendor fixup 解析到 disabled 占位，而不是落到真实设备。新增的 disabled 节点**必须使用全新的 label 和节点名，不能复用这些 overlay 目标标签**，否则原厂 DTBO 可能改它的属性甚至把 `status` 改回可用。
- 如果更新了设备树，需要做的是编译检查 + 启动 dmesg 对照（确认没有新 probe/错误），而不是只看 `git diff`。

### 5.4 如果启用会怎样

| 场景 | 典型节点 | 启用后的可能结果 |
|---|---|---|
| 主线无匹配驱动 | `mt6359_gauge`、`mediatek,charger`、`snd_audio_dsp`、camera/modem/APU/NFC/指纹等 | 平台设备创建后没有驱动绑定，通常**静默无功能**（不会因此变成可用），但可能被 `of_find_compatible_node()` 类全局查找命中；需逐项核对 |
| 有主线驱动但资源不齐 | `spi`、`uart1`、`msdc`、USB XHCI、热敏/热控 | 缺 clock/pinctrl/regulator/PHY/中断/电源域时 probe 报错或 `-EPROBE_DEFER`，dmesg 出现 error/warn，设备处于半初始化状态；未必导致启动失败 |
| 改动共享资源 | MT6360 其他 BUCK/LDO、DISP/MMSYS 额外块、vendor CPU/GPU/GPU 时钟电源节点 | 可能改变供电/时钟/引脚/电源域，影响现有显示、触控、音频、Wi-Fi、GPU；严重时挂死或掉电。必须逐项移植和单变量验证 |
| 直接粘贴反编译 vendor DTS | 全部 | DTC 编译失败或引用错误节点，不能作为“先加上 disabled”的捷径 |

按当前缺口逐项判断：

- **热管理**：`therm_ctrl` 与 `thermal-sensor*` 可以做 disabled 参考节点（传感器若使用已存在的 `mt6359_adc` 通道，引用可解析），但当前 defconfig 只有 `CONFIG_MTK_THERMAL=m`，本次构建不产出 modules，且主线 thermal 驱动匹配表没有 MT6873/MT6875 的 `therm_ctrl`；**启用也不会产生热保护**，必须另做驱动、`thermal-zones` 与 cooling 配置。
- **电量计/充电**：`mt6359_gauge`、`bat_gm30`、`mediatek,charger` 在当前主线没有匹配驱动；启用只会得到无驱动设备（通常不报错、无功能）。要真正支持需移植驱动，并避免与已启用的 `mt6360_charger` 同时争抢同一充电芯片。
- **USB Host**：vendor 的 `usb_xhci` compatible 为 `mediatek,mt67xx-xhci`，不能原样绑定主线 XHCI；`mainline-7.3.8` 已按主线方式改用 `mediatek,mt6873-xhci` 回退 `mediatek,mtk-xhci`，补 `mtu3` OTG/role-switch、XHCI 子节点、时钟/中断和 `mt6360-tcpc` connector 属性；覆盖 USB2 High-Speed Host，枚举与 host↔device 往返已实机验证。本机端口仅 USB 2.0，USB3 SuperSpeed/redriver 硬件不支持；OTG 1.1 A 限流与 5 V 固定 PDO PD 为新增待实机项，9 V+ 快充策略未做。
- **SPI / UART1 / MSDC**：主线有 `SPI_MT65XX=y`、`SERIAL_8250_MT6577=y`，但需要核对 clock/pinctrl/供电；`msdc` 的 vendor compatible（`mediatek,msdc`）不在主线 `mtk-sd` 匹配表内，需另做驱动适配。可先做 disabled 参考，启用必须逐项验证。
- **相机、基带、SCP/SSPM/ADSP、多媒体/AI、传感器/NFC/指纹/马达**：vendor compatible 通常无主线驱动匹配，整块启用只会得到未绑定设备（无功能、不等于可用），且依赖大量未移植的电源域、IOMMU、firmware、reserved-memory；不能作为支持这些硬件的捷径。

### 5.5 建议

- **当前主线不加入任何 disabled vendor 节点**；本文已把缺口记录完整，避免死节点与 overlay 副作用。
- 如果以后确实需要“先占位不启用”，在**独立实验分支**按小节 6 的流程做，不要混入默认 `mainline-7.3.8`。
- 启用任何节点前，先确认对应 driver + binding + clock/power/pinctrl/regulator 均已就绪；不要用“批量把 vendor DTS 改成 `disabled` 再逐个改 `okay`”的方式推进。

## 6. 后续受控流程（若将来要加 disabled 节点）

1. 从 `mainline-7.3.8` 开独立实验分支；不改默认分支的 DTS。
2. 只选少量当前准备移植的节点，按主线 binding 手工改写为符号引用；使用全新 label（例如 `dt_ref_*`），不使用 `lk_overlay_targets` 的 label。
3. 所有新增节点 `status = "disabled"`，不修改现有启用的节点；避免重复单元地址与重复 compatible。
4. 编译 `mediatek/mt6875-atom-usb.dtb` 并反编译核对节点与 status；启动后对比 baseline dmesg，确认没有新增 probe / 错误 / WARN。
5. 将来逐块启用时，一次只改一个节点，先核对 clock/pinctrl/regulator/PHY/电源域，再确认能否 probe；不能批量切 `okay`。

## 7. 相关文档

- [`STATUS.md`](STATUS.md)：当前默认路线、实测边界、未完成项与替代方案。
- [`AGENTS.md`](../AGENTS.md)：长期工程约束、设备纪律与改动流程。
- [`wifi/README.md`](../wifi/README.md)、[`panvk-v9/README.md`](../panvk-v9/README.md)：子系统说明。
- `docs/legacy/`：早期 bring-up 历史快照，只作追溯。
