# MT6360 / atom 22.5W 快充栈移植（charger_bomb）

状态日期：2026-12-31。实验分支 `charger-fastcharge`（基于 `charger-ichg-2a@54d6f4099`），**未合入 `mainline-7.3.8`，未启用**。

## 1. 原厂源码与配置（已核对）

`MiCode/Xiaomi_Kernel_OpenSource` 的 `cezanne-r-oss` 分支直接包含 atom 的 vendor 文件：

- `arch/arm64/boot/dts/mediatek/atom-mt6873.dtsi`、`atom.dts`
- `arch/arm64/configs/atom_user_defconfig`
- `drivers/power/supply/mediatek/charger_bomb/`（50 个文件，Makefile 编入 `charger_class.o mtk_charger.o mtk_switch_charging.o mtk_pdc_intf.o mtk_chg_type_det.o mtk_pe40_intf.o mtk_linear_charging.o adapter_class.o mtk_pd_adapter.o mtk_switch_charging2.o mtk_intf.o mtk_pe40.o mtk_pdc.o`；按配置再编 `xmusb350.o` 等）
- `drivers/power/supply/ti_bomb/`：`bq2597x_charger.c`、`bq25970_reg.h`、`cp_qc30.c/.h`、`pd_policy_manager.c/.h`
- `drivers/misc/mediatek/pmic/mt6360/pmu/mt6360_pmu_chg.c` 与 `inc/mt6360_pmu_chg.h`（MT6360 充电寄存器/charger_class 后端参考）

`atom_user_defconfig` 原厂充电相关配置（节选）：

```
CONFIG_MTK_EXTERNAL_CHARGER_TYPE_DETECT=y
CONFIG_MFD_MT6360_PMU=y
CONFIG_MT6360_PMU_CHARGER=y
CONFIG_TCPC_MT6360=y
CONFIG_MTK_CHARGER=y
CONFIG_MTK_CHARGER_BOMB=y
CONFIG_BQ2597X_CHARGE_PUMP=y
CONFIG_XMUSB350_DET_CHG=y
```

说明：`CONFIG_MTK_CHARGER_CEZANNE`、`CONFIG_MTK_CHARGER_CANNON` 未启用；实际使用 **`charger_bomb`** 目录，而不是 `drivers/power/supply/mediatek/charger/`（通用）或 `charger_agate/`。

## 2. atom 原厂参数（`atom-mt6873.dtsi` 原文数值）

- `&lk_charger`：`max_charger_voltage = 14500000`；`usb_charger_current = 500000`；`ac_charger_current/input_current = 1500000`；`ta_ac_charger_current = 1500000`；`pd_charger_current = 1500000`。
- `&charger`：
  - `algorithm_name = "SwitchCharging2"`；`battery_cv = 4450000`；`max_charger_voltage = 14500000`；
  - `enable_vote; enable_cv_step; enable_ffc; enable_sw_jeita; enable_min_charge_temp;`
  - `step_a=4250000 step_b=4450000 current_a=4420000 current_b=3536000 current_max=6000000 step_hy_down_a/b=150000`；
  - `non_ffc_ieoc=200000 non_ffc_cv=4450000 ffc_ieoc=550000 ffc_cv=4490000`；
  - JEITA CV：`above_t4/t3_to_t4=4100000`，其余档 `4450000`；温度阈值 `t4=60(退58), t3=48(退47), t2=15(进13), t1p5=10(进8), t1=5(进2), t0=0(进-2), tn1=-10, neg_10=-10`；
  - FCC：`t3_to_t4=2210000, t2_to_t3=4000000, t1p5_to_t2=3536000, t1_to_t1p5=2210000, t0_to_t1=884000, tn1_to_t0=442000`；
  - `min_charge_temp=0(退2) max_charge_temp=60(退58)`；
  - `xm_pps_single_charger_input_current=3000000 xm_pps_single_charger_current=6000000 xm_pps_dual_charger_input_current=3000000 xm_pps_dual_charger_chg1_current=500000 xm_pps_dual_charger_chg2_current=2500000 xm_pps_max_vbus=12000000 xm_pps_max_ibus=3000000 xm_pps_single_charger_current_non_verified_pps=4800000`；`pd_vbus_upper_bound=9000000`；`ac_charger_input_current=1500000 ac_charger_current=2000000 non_std_ac_charger_current=1000000`；`use_xmusb350_do_apsd; disable_soc_decimal`；
  - `qcom,thermal-mitigation-*` 降流表（DCP/QC3P5/QC3/QC3-CLASSB/QC2/PD-BASE）。
- `&mt6360_pmu { chg { cv = <4450000>; ieoc = <200000>; }; };`
- `&i2c9`（`clock-frequency = <100000>`）下：
  - `bq2597x-standalone@66`：`compatible="ti,bq2597x-standalone"`，中断 `GPIO3` 下降沿，pinctrl `bq2597x_int_default`；阈值 `bat-ovp=4525, bat-ovp-alarm=4480, bat-ocp=7000, bat-ocp-alarm=6000, bus-ovp=12000, bus-ovp-alarm=11000, bus-ocp=3750, bus-ocp-alarm=3500, die-therm=145, ac-ovp=14, sense-resistor=5mΩ`；部分保护 disable 项按原位照搬。
  - `xmusb350-charger@35`：`compatible="xm,xmusb350-charger"`，中断 `GPIO1` 下降沿，`xmusb350_rst_gpio=<&pio 126>`、`sda=<&pio 121>`、`scl=<&pio 120>`、`mi,connect_therm=<&pio 127>`，`en_bc12/en_hvdcp/en_intb/en_sleep`；pinctrl `xmusb350_*_normal/isp`（GPIO120=SDA9 / 121=SCL9）。
- `&cp_qc30`、`&usbpd_pm`（Xiaomi 私有 QC3+/PD 策略参数）与 `&pd_adapter { mi,non-mtk-pps-ctrl; }` 也在 `atom-mt6873.dtsi`。

## 3. 移植缺口与依赖（代码核对）

- `charger_bomb/mtk_charger.c`（4923 行）依赖 vendor 目录外头文件：`mt-plat/charger_type.h`、`mt-plat/mtk_battery.h`、`mt-plat/mtk_boot.h`、`pmic.h`、`mtk_gauge_time_service.h`、`<linux/power/mtk_charger_intf_mi.h>`、`<tcpm.h>` 等；`mtk_switch_charging2.c`（1456 行）有 `xm_pps` 字段（含 `xm_pps:0` 日志），`xmusb350.c` 2984 行依赖 `mt-plat/charger_class.h`、`charger_type.h`、`upmu_common.h`、`mtk_charger_intf.h`；`bq2597x_charger.c` 2652 行依赖 `bq25970_reg.h` 与 `linux/power_supply` API。
- 主线 7.3.8 无这些 vendor 头文件/符号；需要一层最小兼容头（`mt-plat/*`、`pmic.h`、`tcpm.h`、`mtk_gauge_time_service.h` 等）或等价改写，并替换 4.14→7.3 的 API（如 `power_supply_property`、`of_gpio`、`workqueue`、attribute 组等）。
- 目标架构（见 `docs/STATUS.md` 的 `charger-ichg-2a` 说明）：**保留主线 `mt6360_charger.c` 作为底层 regmap/OTG/5V 基座**，新增 `charger_class` 后端 ops 提供给 `mtk_charger`/`SwitchCharging2`；vendor 栈接管充电时暂停 ICHG/AICR 直写，失败/禁用时回退 `charger-ichg-2a` 的 5V/2A+ICHG 2A 路径。`mt6360_pmu_chg.c` 作为寄存器位/ADC 换算参考，不整体替换现有驱动。

## 4. 当前进度

- [x] 找到 atom 精确 vendor 源码（`cezanne-r-oss` 的 `charger_bomb`/`ti_bomb`/`mt6360_pmu_chg.c`）并本地归档到 `D:\AAPP\charger-fastcharge-20261231\upstream\cezanne\`。
- [x] 核对 atom 原厂 DTS/defconfig 的全部快充参数与节点（见上）。
- [x] P0：现有小米旗下充电宝在原厂 Android 充电栈下实测确认可触发高压快充：`USB_DCP`→`USB_PD`，电池侧样本最高电压 **4582 mV**（14:41:50，3502 mA）、最高电流 **3541 mA**（14:42:12，4577 mV），电池侧功率约 **16.2 W**；15%→18%、电池温度 23→27°C、总历时约 3 分 22 秒。用户说明第一次插到约 9V 后主动拔线，14:42:38 的 Discharging 是第一次手动拔出；14:42:43 第二次插入后重新 USB_DCP→USB_PD、电流从约 0.09A 再爬升到 2.611A，约 14:43:44 最终拔出；第二次观察到的 5.2V/0.1A→约 8V→短暂回 5.1V→再升 8V→缓升到 9.7V/2A、常约 1.7A 对应用户描述。电池 4.58V×3.5A 与输入约 9.7V×1.7A 功率相符，符合 2:1 电荷泵直充特征；可作后续验收配件。证据与局限见测试工作区 `D:\AAPP\charger-fastcharge-20261231\p0-20270101\README.md`（CSV 无 VBUS/IBUS 列，9.7V/2A 为用户观测；dmesg 高压段已被环形缓冲覆盖）。
- [~] P1：vendor 源落位 + 兼容头/API 适配，使 `charger_bomb`、`xmusb350`、`bq2597x` 在实验分支可编译但不启用。首个分片已编译通过：`ti_bomb/bq2597x_charger.c`（`drivers/power/supply/mediatek/ti_bomb/`）按 7.3 API 改写 i2c probe/remove、`power_supply_config.fwnode`，移除旧 `*.owner`；在 `power_supply` 枚举/属性表尾部追加该驱动用到的 17 个 TI 自定义属性（不改动原有属性枚举顺序）；SC8551 ADC 换算由 NEON 浮点改为整数定点；移除对本地 static 符号的 `EXPORT_SYMBOL_GPL`。`CONFIG_BQ2597X_CHARGE_PUMP=y` 仅编译内建，DTS 尚无节点故不会 probe。CI run `52981244345`（commit `9eda2e967`）`kernel` success、`builtin-check PASS`；`publish-release` skipped，未合入默认分支。
- [~] P2：xmusb350/bq2597x 只读探测（代码与镜像就绪，待实机验证）：两驱动加 `xm,read-only-probe`/`ti,read-only-probe` 门控——寄存器写封装统一返回 -EPERM（ratelimited 日志）、跳过固件加载/复位脉冲/ISP sysfs/init_device；xmusb350 迁移到 GPIO descriptor（`xmusb350-rst-gpios`/`connect-therm-gpios`，read-only 下不取 SDA9/SCL9 以避免与 i2c9 pinctrl 冲突），vendor usb/charger/main/bms psy 在 read-only 下可选并回退本地 `mt_charger` 兜底；DTS 在 `&atom_i2c9`（pinctrl SCL9/SDA9=GPIO120/121 func1，100 kHz）下新增 `xmusb350-charger@35` 与 `bq2597x-standalone@66` 只读探测节点（IRQ GPIO1/GPIO3 下降沿），vendor charger 核心不启用（无 `mediatek,charger` 节点）。测试镜像 `atom-recovery-p2-readonly.img`（134217728 B，sha256 `f3b298f0df6071d289bf0d6b133c4cfd32232faa35b279b3bea0924fc23dea84`，模板 vbmeta/footer 与 cd181d4dc 发布一致，内核取自 CI run `53134994536` @ `14a701d3f`）已打包核验，待实机刷写验证。
- [ ] P3：5V 由 `SwitchCharging2` 接管（含 JEITA）。
- [ ] P4：PE4/PPS/XM-PPS 升压 + bq2597x 电荷泵实测（上限 12V/3A 输入，原厂 10V/2.25A 档目标）。

**约束**：用户明确确认前不合入 `mainline-7.3.8`、不发 Release；只刷 `recovery`，`boot` 不动；不自动重启；不盲写未经核对的寄存器。

## 5. P1 分片进度

- 分片 1（已完成，仅编译）：`bq2597x` 独立电荷泵驱动。它是自包含 `power_supply` 驱动（未引用 `charger_class`/`mtk_charger`），适合作为首个可编译切片；当前仅编译，无 DTS 节点、不启用、不写寄存器。CI `52981244345` 成功且 `builtin-check PASS`，编译有若干未使用函数告警（移除 vendor 导出后产生，不影响链接）。后续切片：`xmusb350` 检测驱动、`charger_bomb` 核心（`charger_class`/`adapter_class`/`mtk_charger`/`SwitchCharging2`）及 `mt6360_charger` 后端适配。
- 分片 2（已完成，仅编译）：`charger_bomb/charger_class.c`、`adapter_class.c`、`adapter_class.h`、`tcpc_mi.h` 与 `include/mt-plat/charger_class.h`。适配 7.3 API：`class_create(name)` 单参数、移除 `struct class` 已不存在的 suspend/resume 回调赋值、`dev_groups` 数组改为 `const ... * const`；`adapter_class.c` 在 include 后 `#undef get_current_state` 以避开 `sched.h` 同名函数式宏与 vendor ops 字段冲突。`CONFIG_MTK_CHARGER_BOMB=y` 仅编译内建：`subsys_initcall` 只创建 `switching_charger` 与 `Charging_Adapter` 两个 class，当前未注册任何 charger/adapter 设备、不 probe、不写硬件。CI run `53105842808`（commit `a3402c6f3`）`kernel` success、`builtin-check PASS`、`release-bundle` success、`publish-release` skipped；存在未使用 `charger_suspend/adapter_suspend` 等告警，不影响链接。下一分片：`xmusb350` 检测驱动与最小 vendor 头兼容层。
- 分片 3（已完成，仅编译）：`charger_bomb/xmusb350.c` 检测驱动与最小 vendor 头兼容层。落位 vendor `xmusb350.c`（仅按 7.3 改为单参数 i2c probe、void remove）及 `mtk_charger_intf.h`/`mtk_charger_init.h`/`mtk_pe_intf.h`/`mtk_pe20_intf.h`/`mtk_pe40_intf.h`/`mtk_pe50_intf.h`/`mtk_pdc_intf.h`、`include/mt-plat/{charger_type,mtk_charger,mtk_battery,prop_chgalgo_class}.h`、`include/mtk_gauge_time_service.h`（`struct timespec`→`struct timespec64`）；`include/mt-plat/upmu_common.h` 为最小子集（仅 `Charger_Detect_Init/Release` 原型，vendor 版会拉入不存在的 `mach/upmu_hw.h`）。`include/linux/of_gpio.h` shim 的 `of_get_named_gpio()` 目前是返回 `-ENOENT` 的编译桥（7.3 已移除该 API，P2 加 DTS 前需先把 xmusb350 改为 GPIO descriptor）；`charger_bomb_compat.c` 用 legacy gpio + devm action 重建 `devm_gpio_request()/devm_gpio_free()`，并为 `charger_manager_get_by_name/enable_charging`、`chg_set_fastcharge_mode`、`Charger_Detect_Init/Release` 提供 weak 编译桩（分片 4/PMIC 后端落地后由强定义覆盖）。`include/linux/power_supply.h` 尾部追加 xmusb350 用到的 18 个属性、5 个类型、`POWER_SUPPLY_PD_INACTIVE/ACTIVE/PPS_ACTIVE` 状态枚举及 `union power_supply_propval.arrayval[50]`。`CONFIG_XMUSB350_DET_CHG=y`（依赖 I2C、GPIOLIB、MTK_CHARGER_BOMB）仅编译内建；无 DTS 节点，不 probe、不写硬件。CI run `53120301528`（commit `067536464`，含落位提交 `bcb76912f`）`kernel` success、`builtin-check PASS`、`release-bundle` success、`publish-release` skipped；仅剩 vendor 原有风格告警（duplicate const、missing prototypes）。下一分片：分片 4（`mtk_charger`/`SwitchCharging2` 等核心）。
- 分片 4（已完成，仅编译）：`charger_bomb` 核心 12 个 .c（`mtk_charger`、`mtk_switch_charging`、`mtk_switch_charging2`、`mtk_pd_adapter`、`mtk_pdc`、`mtk_pdc_intf`、`mtk_pe40`、`mtk_pe40_intf`、`mtk_chg_type_det`、`mtk_linear_charging`、`mtk_intf`、`prop_chgalgo_class`）+ 目录内配套头（`mtk_switch_charging.h`、`mtk_intf.h`、`mtk_pdc.h`、`mtk_pe40.h`、`mtk_pe50.h`、`mtk_linear_charging.h`）与 vendor `tcpm.h` 原文。7.3 适配：`<tcpm.h>` 依赖的最小 shim（`tcpci_config.h` 不透明 `tcpc_device`、`tcpm_pd.h` 补 `pd_status`/`pd_source_cap_ext`/`pd_pps_status`/`PDO_MAX_NR` 等，`CONFIG_TCPC_CLASS`/`CONFIG_USB_POWER_DELIVERY` 未启用时 tcpm.h 走内置 static inline no-op stub）；`include/pmic.h`、`mt-plat/mtk_boot.h`（boot_mode 枚举，去掉与 alarmtimer.h 冲突的 ALARM_* 值）、`mach/upmu_sw.h`/`upmu_hw.h` 空壳、`include/upmu_common.h` 根别名；`class_create()` 单参、`struct class_device`→`struct device`、cdev `file_operations` 去 owner、procfs `file_operations`→`proc_ops` + `pde_data()`、`charger_wakelock` 由内嵌 wakeup_source 改为 `wakeup_source_register()` 指针、全部 `get_monotonic_boottime`/`timespec_sub/add/compare`→`timespec64*`、`alarm_start`→`alarm_start_timer`、`strncpy`→`strscpy`、`prop_chgalgo` algo 强定义用 `#ifdef CONFIG_RT_PROP_CHGALGO` 门控（未启用走头文件 inline stub）、`.owner`/int remove/void remove 等；`charger_bomb_compat.c` 扩充 weak 桩（`pmic_*`、`upmu_*`、`get_boot_mode`、`battery_get_*` 燃料计查询、`suppld_maxim`）。`power_supply.h` 再追加 17 个属性（CAPACITY_RAW、THERMAL_INPUT_CURRENT、FAST_CHARGE_CURRENT、FASTCHARGE_MODE、REAL_TYPE、PD_AUTHENTICATION、HVDCP3_TYPE、TYPEC_MODE、PD_TYPE、INPUT_CURRENT_NOW、QUICK_CHARGE_TYPE、TYPEC_CC_ORIENTATION、TYPEC_POWER_ROLE、TYPE_RECHECK、TEMP_CONNECT、MTK_SOC_DECIMAL_RATE、MTBF_CUR）、`POWER_SUPPLY_PD_NONE/FIXED/PD30/APDO` 协商类型枚举与 `enum power_supply_typec_mode`，sysfs 表同步。所有核心入口均为 DTS-matching platform driver（`mediatek,charger`、`mediatek,pd_adapter`、`mediatek,mt-charger`），无 DTS 节点不 probe、不写硬件；tcpm 接口全部走 no-op stub。CI run `53132112676`（commit `92a387381`）`kernel` success、`builtin-check PASS`、`release-bundle` success、`publish-release` skipped。下一阶段：P2 上机准备（xmusb350 GPIO descriptor 迁移与只读门控、mt6360 charger_class 后端、DTS 节点、recovery 测试镜像）。

## 5. P2 实机只读探测与 i2c9 多通道偏移修复（charger-fastcharge 分支，未合入默认分支）

- 只读探测测试 recovery：在 `atom_i2c9` 上启用 `xmusb350@35`（`xm,read-only-probe`）与 `bq2597x@66`（`ti,read-only-probe`）；两驱动写路径全部门控返回 `-EPERM`，跳过固件加载、复位、ISP 与 sysfs，vendor `mtk_charger` 核心仍无 DTS 节点不 probe。
- 实机现象：i2c9 控制器与 interrupt 注册成功、引脚 mux 正确（GPIO120/121 func1 SCL9/SDA9）、传输期间 `imp_iic_wrap_s` 门时钟使能计数为 1，但每次 I2C 传输均返回 `-ETIMEDOUT`，`/proc/interrupts` 中 11d02000.i2c 中断计数为 0（控制器未产生完成中断）。
- 根因：原厂 DT 中 i2c9 带 `ch_offset_default = 0x100`，原厂 `i2c-mtk.c` 对工作寄存器统一使用 `base + ch_offset + V2_offset` 访问（shadow 寄存器组仅 init 阶段使用）。主线 `i2c-mt65xx` 无通道偏移概念，直接访问 `base+0`，START 等写入未落到 i2c9 实际通道寄存器组。
- 修复：`drivers/i2c/busses/i2c-mt65xx.c` 新增可选 DT 属性 `mediatek,ch-offset`（probe 中 ioremap 后将 `i2c->base` 前移该偏移，并校验偏移在资源范围内），`mt6875.dtsi` 的 `atom_i2c9` 设置 `mediatek,ch-offset = <0x100>`。CI run `53144911747` kernel success、builtin-check PASS、publish-release skipped；只读探测结果待实机验证。

## 6. P2 v4 实机结果与 v5 修正（charger-fastcharge 分支，未合入默认分支）

- v4 recovery（sha256 `10a82bf8b4657d08244e721c9fe360c53861193a9fb7ecd83c30a363365ab588`，Image.gz `2f5a0500…`，commit `19f50cbea`，boot 未动）实机启动后的 pstore `console-ramoops-2`（50,430 B）确认 i2c9 通道偏移修复生效：
  - bq2597x：I2C 读成功，work mode Standalone，`Part Num:0`，`INT_STAT=0x06`，只读探测门控日志 `read-only probe = 1`，未出现任何寄存器写尝试；
  - xmusb350：vendor id 读成功（probe rc=0），`charger type [0x03]`、`error state [00]`，`read-only probe = 1`，未出现寄存器写尝试；
  - 但用户态尚未起来：日志到 `Run /init`、`atom-init: cleared misc BCB` 与首次 CRTC 更新后中断，2.09s 报 `[CRTC:61:crtc-0] vblank wait timed out`，22.07s 起 RCU stall 只报 CPU0 且 NMI 无应答；linuxdata 持久化 journal 仍停在 21:32:45，说明未进入 rootfs/systemd，USB ACM gadget 未出现。两次重启复现，短按电源无响应、长按回 Android。
- v5（诊断 + 收窄，同一 charger-fastcharge 分支）：
  - xmusb350 / bq2597x 在 `read-only` 模式下不再调用 `devm_request_threaded_irq`、不 `device_init_wakeup`；bq2597x 不创建 debugfs/sysfs，resume 直接返回（只读模式下 `usb_psy` 为 NULL），suspend 直接返回；
  - `i2c-mt65xx` 中断处理增加每控制器计数（前 5 次与每 1,000,000 次打印 stat），达到 500,000 次时屏蔽中断并报错，作为中断风暴兜底；
  - initramfs `init.sh` 增加 `scanning rootfs`、`rootfs found: <dev>`、`switch_root <dev>` 三处 kmsg 进度日志；
  - 目的：区分 charger IRQ/psy 副作用、i2c9 中断风暴或其他早期卡死；v5 镜像构建与实机验证状态另行记录。
- v5 镜像与 CI：commit `21bb328cd`，CI run `53149944818`（`kernel` success、`builtin-check PASS`、`publish-release skipped`）；`Image.gz` sha256 `e25875435fd16f1a4807fd7cb8a5df19800cd50f2d9752f79679f4d416516224`、DTB 同 v4（`2a30b491…`）、initramfs `671581a7cacc4a9afa01535ed77ce382be284e72de90d3b30c98a97177ba4d12`；recovery `p2-image/atom-recovery-p2-readonly-v5.img`（134217728 B，sha256 `7b88506abf4436b7f35ab87f071c25a1958ca5b2ead66868cd79b027fce7f048`，模板 `f60c5e80…`，vbmeta/footer 原样），待用户确认后只刷 recovery 实机验证。
- v5 实机验证（2027-01-01 22:24，内核 `7.3.8-g21bb328cd01`，boot_id `baeecc1f-c708-46db-b38f-20d8218ae798`，recovery `7b88506a…`，boot 未动）：只刷 recovery 后正常进入 Arch：`atom-init` 依次输出 `scanning rootfs` → `rootfs found: /dev/sdc60` → `mounted rw /dev/sdc60` → `resize2fs rc=0`；bq2597x probe 成功（`Part Num:0`、`INT_STAT=0x06`、work mode `Standalone`），xmusb350 probe 成功（vendor id 读取 rc=0、`charger type [0x03]`、`error state [00]`），两者 `read-only probe = 1`；`dmesg` 无任何寄存器写跳过日志（0 条），真实 `Oops/Internal error/RCU stall/vblank wait timed out` 0 条；i2c9 中断计数 206 且稳定（未见中断风暴）；电池 `Charging`、`mt6360-chg online=1`；`systemd-logind`/`atom-denial`/`iwd` active。结论：v4 的早期卡死由只读探测新增的 charger IRQ 注册/wakeup/debugfs/sysfs 暴露路径引起（v5 跳过这些后恢复正常），具体单一机制未再细分；用户实测：亮屏时短按电源键熄屏、再短按亮屏且不关机，亮屏后输入密码可回桌面（Denial `powerButtonAction=dpms` 在 v5 内核上生效）。

## 8. P3 接线与 v6 构建（vendor 栈启用，待实机验证）

- 桥接（提交 `77c2bbfaf`，CI run `53154375044` kernel success）：新增 `drivers/power/supply/mediatek/charger_bomb/charger_psy_bridge.c`，`subsys_initcall` 注册 `usb`/`charger`/`main` 三个 power supply，drvdata 使用 vendor `struct mt_charger` 并自带最小 `cti`，`usb.get_property(REAL_TYPE/VOLTAGE_NOW)` 动态读取 `Charger_Identify`（xmusb350）的 `QC35_CHG_TYPE`/`QC35_VIN` 并映射为 `POWER_SUPPLY_TYPE_*`；`charger.set_property(CHARGE_TYPE)` 更新 `mt_chg->chg_type` 与 `usb_plug` 并通知 `usb` psy；同时提供强定义 `battery_get_vbus`（QC35_VIN，mV）、`battery_get_bat_voltage/current/current_mA/soc/uisoc/bat_temperature`（读取主线 `battery` psy 的 VOLTAGE_NOW/CURRENT_NOW/CAPACITY/TEMP）。PD 相关属性当前返回 INACTIVE/0（P4 再接）。
- DTS（提交 `ea4fed405`，CI run `53155216337` kernel success、builtin-check PASS、publish-release skipped）：`mt6360_charger` 节点新增 `mediatek,charger-class-backend`；`xmusb350` 去掉 `xm,read-only-probe`（全功能 probe，注册 `secondary_chg` 与 `Charger_Identify`）；新增根节点 `atom-charger`（compatible `mediatek,charger`，`algorithm_name = "SwitchCharging2"`，参数照搬原厂 `atom-mt6873.dtsi`：`battery_cv=4450000`、`max_charger_voltage=14500000`、vote/cv_step/ffc/sw_jeita/min_charge_temp 门控与 JEITA/FFC 表、ac/usb/thermal-mitigation 表、xm_pps 参数等）。`bq2597x` 保持只读（`ti,read-only-probe`）。
- v6 recovery：Image.gz `20c074d30afc675535a00e27f75069f6b6d178b43e642c93607efa4d4906137e`，DTB `3bff9677a2bf86f7303b94b4060e2e79f83db0f59d497cc69f8d7de39904fae8`（DTB 含 `atom-charger`/`SwitchCharging2`/`charger-class-backend`），initramfs 同 v5（`671581a7…`），模板 `f60c5e80…`；`p2-image/atom-recovery-p3-v6.img` 134217728 B，sha256 `d86db9acd62763c30a5dc7f3c6aca8fa3525b889fa269bf1f5bf4b8726d7d49a`。已校验 Image 含桥接与 vendor 字符串；尚未实机刷写。
- 预期风险与观察点：vendor 线程接管 ICHG/AICR/CV（充电策略首次真正生效），若 probe/空指针/充电异常需以串口 dmesg 定位并回退 v5 recovery（`7b88506a…`）。
- v6 实机（2027-01-01 23:1x）：两次启动均自动关机并回 Android；无 pstore Arch 日志，linuxdata journal 最后仍为 22:28:33。根因：vendor 充电线程 `check_battery_exist()` 每轮调用 `pmic_is_battery_exist()`，compat weak 桩返回 false，连续 3 次判“电池不存在，shutdown”后 `orderly_poweroff(true)`——发生在 late_initcall 充电线程首次运行、rootfs/init 尚未启动时。修复（提交 `d1f6f5d13`，随后 `7b94f0706` 去掉与 `mtk_chg_type_det.c` 重复的 `upmu_is_chr_det` 强定义）：`charger_psy_bridge.c` 强定义 `pmic_is_battery_exist()` 返回 true、`upmu_get_rgs_chrdet()` 返回 `cti.usb_plug`；电池数据继续由 `battery_get_bat_voltage/current/soc/uisoc/temperature` 读主线 `battery` psy（不存在或失败时返回 0/mV、mA、-1、250 回退）。CI run `53157457948` 因 `upmu_is_chr_det` 重复定义失败；重建 CI run `53158134690` kernel success、builtin-check PASS、publish-release skipped。
- v7 recovery：Image.gz `812742f4e682d5ab457af31c1f7e7f79e62c09437751ff05c6fe2c94392e7c89`（含 `pmic_is_battery_exist`/`upmu_get_rgs_chrdet` 字符串），DTB 同 v6 `3bff9677…`，initramfs 同 v5 `671581a7…`；`p2-image/atom-recovery-p3-v7.img` 134217728 B，sha256 `f8ff85b0a778d54a176d0dad35fe8eb0913930df07299919108f5d3d1de64f94`，待用户确认后只刷 recovery 重测。
- v7 实机（2027-01-01 23:36，内核 `7.3.8-g7b94f07062bd`，boot_id `dcf21b49-19c4-4c03-a10c-57c6f52cadb6`，recovery `f8ff85b0…`，未插充电器、仅连 PC USB）：正常进入 Arch，`atom charger psy bridge registered (usb/charger/main)`、`charger_class backend registered (primary_chg)`、xmusb350 `read-only probe = 0`、`mtk_charger_probe` → `found SwitchCharging2` / `Found primary charger [mt6360_chg]`，真实错误 0；`battery` 为 adc-battery（V=4341mV、I=5mA、TEMP=34650、无 CAPACITY）。发现：① xmusb350 全功能 probe 强制 `power_supply_get_by_name("bms")`，缺失时 `-EPROBE_DEFER` 反复重试，导致 `Charger_Identify` 未注册、充电类型检测未运行，vendor 线程日志 `Vbat=4330,Ibat=5,I=0,VChr=0,T=34920,Soc=-1:-1,CT:0:0 hv:1 pd:0:0`、`usb/charger` online=0；② adc-battery TEMP 为毫摄氏度而 vendor 期望 0.1°C，且无 SOC。修复（提交 `3cd74806c`）：桥接注册 `bms` psy（CAPACITY/CAPACITY_RAW/TEMP/FASTCHARGE_MODE/AUTHENTIC，SOC 用电压 3.40–4.45V 线性估算、CAPACITY_RAW=SOC×100）；`battery_get_bat_temperature` 对 |temp|>2000 除以 100；`battery_get_soc` 无 CAPACITY 时用估算。CI run `53160007162` kernel success、builtin-check PASS、publish-release skipped；v8 recovery：Image.gz `c1d4565523f6b33728d194ac9ba2db5bd22953036deff594669ee55f44ccc95d`（含 bms 桥接字符串），DTB `3bff9677…`，initramfs `671581a7…`，`p2-image/atom-recovery-p3-v8.img` 134217728 B，sha256 `75788819773fd2444f686af4bc938812dac1485627b1e546c980b45ae1429091`，已只刷入 recovery 并回读一致（boot 未动），待用户手动重启验证。
- v8 实机（2027-01-01 23:48，内核 `7.3.8-g3cd74806cd3c`，boot_id `ea1e7373-8ef0-46fe-ae0e-6caf2657b6df`，recovery `75788819…`，**未插线**启动后黑屏；后插数据线仍无 COM，用户长按回 Android）：pstore 证实内核与 systemd 已启动（atom-init → rootfs → systemd 2.47s，DRM 初始化正常），但 xmusb350 在未供电时 i2c 读全部超时（每次约 2s，reg 0x11/0x12 等），`xmusb350_chip_update_work`（15.6s）因 bms CAPACITY=79 尝试加载 `WT6670F_QC3p.bin`/`_backup`，Arch rootfs 无该固件 → 更新失败；`xmusb350_hard_reset_work`（18.6s）读版本失败（chip_version=0000）。“firmware is bad”是缺固件文件后的正常回退提示。桥接 getter 同步读 xmusb350（`REAL_TYPE` 读 `Charger_Identify.QC35_CHG_TYPE`，`battery_get_vbus` 读 `QC35_VIN`）在未插线时每次触发 2s i2c 超时，拖慢 udev/启动且 vendor 线程 VChr=0。修复（提交 `f9ee07700`）：`REAL_TYPE` 改用 xmusb350 已缓存的 `mt_chg->usb_desc.type`（检测到充电器时由 xmusb350 写入），`battery_get_vbus()` 改读主线 `tcpm-source-psy-*` 的 `VOLTAGE_NOW`（µV→mV），桥接热路径不再访问 xmusb350 i2c；CI run `53162190903` kernel success、builtin-check PASS、publish-release skipped；v9 recovery `p2-image/atom-recovery-p3-v9.img` 134217728 B，sha256 `eb89b1abf7cdfd280695a61b6714c69ba5435ec1dda33ae91acdb4f0e03967f1`，Image.gz `758731e339b864ecbcc46a065c48d47c1be21048926570e867be612ef194185e`，DTB `3bff9677…`，initramfs `671581a7…`；已只刷入 recovery 并回读一致（boot 未动），待用户手动重启验证。

## 9. P4 升压路径评估（离线分析，2027-01-01）

- 主线 `drivers/usb/typec/tcpm/tcpm.c` 已内置标准 PPS 协商：`tcpm_pps_activate()`、`tcpm_aug_set_out_volt()`、`tcpm_aug_set_op_curr()` 通过 `tcpm-source-psy-*` 的 power_supply 属性暴露。写 `ONLINE = TCPM_PSY_PPS_ONLINE (2)` 激活 PPS（首次以当前 supply_voltage/current_limit 请求 APDO）；激活后写 `VOLTAGE_NOW`（µV，内部 /1000 转 mV）与 `CURRENT_NOW`（µA，/1000 转 mA）触发 `SNK_NEGOTIATE_PPS_CAPABILITIES`；`tcpm_psy_prop_writeable()` 对 ONLINE/VOLTAGE_NOW/CURRENT_NOW 返回可写，`power_supply_sysfs` 据此允许 sysfs 写入。写 `ONLINE = TCPM_PSY_FIXED_ONLINE (1)` 退回固定档。
- 结论：标准 C-to-C PPS 充电器路径不需要 vendor PE4/tcpc，只需策略层（后续内核驱动或测试脚本）按温度/电量计算目标电压电流并写上述属性；可先做无 vendor 依赖的 PPS 实机验证。
- 限制：用户现有 USB-A 转 C 小米魔改充电器（约 9.7V/1.7A 档）属于非标准/私有协议，标准 PPS 路径未必适用；原厂 10V/2.25A 档还需要 xmusb350 HVDCP/QN 或 Mi PPS 与 bq2597x 电荷泵协同，vendor `xm_pps`/PE4/`mtk_pd_adapter` 依赖 vendor tcpc/PD 栈，当前主线仅启用标准 TCPM，未接入 vendor PD 消息层。P4 选项：先用标准 PPS 验证升压与 bq2597x 直充，再评估私有协议路径。

## 7. P3：mt6360 charger_class 后端（仅编译验证，未启用）

- 主线 `drivers/power/supply/mt6360_charger.c` 新增由 DT 布尔属性 `mediatek,charger-class-backend` 门控的可选 `charger_class` 后端：注册 `primary_chg`（alias `mt6360_chg`），ops 覆盖 plug_in/out、enable、set/get ICHG/CV/AICR/IEOC/MIVR、get_mivr_state、enable_termination、powerpath、safety_timer、kick_wdt、is_charging_done、dump_registers、event(EOC/RECHARGE)，其余 ops 为空返回 -ENOTSUP；启用该后端时 `mt6360_sync_input_limit` 直接返回，不再由主线自动改写 AICR。
- `drivers/power/supply/Makefile` 在 `CONFIG_MTK_CHARGER_BOMB` 启用时为 mt6360_charger.o 增加 mediatek include 路径。
- 提交 `36a03486c`（缺 set_mivr/set_ieoc 前向声明，CI 失败）→ `7e990e396` 修复，CI run `53153094883` kernel success、builtin-check PASS、publish-release skipped。当前 DTS 未设置该属性，默认行为与 P2 基线一致；带该属性的 DTS/vendor 栈启用与实机验证尚未进行。

## 10. P3 v9 实机结果与 v10/v11 修复（待实机验证）

- v9 插线启动实机（2027-01-02 00:09，内核 `7.3.8-gf9ee07700`? 实际 v9 为 `g758731e339b` 对应 `f9ee07700` 提交构建；boot_id `c38a6257-6b9f-4878-9f24-f88df07c`，recovery `eb89b1ab…`，仅连 PC USB 数据线）：桥接注册 `usb/charger/main/bms`，`xmusb350 read-only probe = 0`，xmusb350 检测到 `MTK type [01] / QC35 type [03]`，`Found primary charger [mt6360_chg]` + `Found secondary charger [xmusb350]`，`usb` online=1 real_type=4、`charger` online=1，`usb voltage_now=5000`（tcpm VBUS 5V），`bms capacity=88 temp=324`，vendor 线程日志 `Vbat=4318,Ibat=37,I=0,VChr=0,T=327,Soc=87:87,CT:0:0`。问题：`charger_psy_event` 不处理 usb/charger psy 的 CHARGE_TYPE 变化，桥接 set_property 未调用 `mtk_charger_int_handler()`，线程在 10.95s 第二次迭代后不再被唤醒，11.27s 检测到的 type 未生效（`CT:0:0`，电池无有效充电电流，mt6360-chg status=Full、ICHG=2000000、CV=4350000）。
- v9 未插线启动实测（用户 2027-01-02 00:06，boot `00882175…`）：仍黑屏约 30s 后用户长按回 Android；journal 显示 systemd/journald 存活，但 bq2597x `get_property`（udev power_supply uevent 遍历属性）在无 VBUS 时每属性 i2c 超时约 2s，bq 寄存器 0x0C/0x0D/0x1E/0x20/0x24/0x18 依序一直读到 34.7s，xmusb350 亦多次超时，故桌面/USB gadget 迟迟不起。
- v10（提交 `7f2b11ebe`，CI run `53164089957`）：桥接 `CHARGE_TYPE` set_property 末尾调用 `mtk_charger_int_handler()`，让 vendor 线程按原厂 chg_type_det 路径 plug-in/唤醒；`ONLINE` set_property 未改。
- v11（提交 `78bb7f21b`，CI run `53164292970` kernel success、builtin-check PASS）：xmusb350 与 bq2597x 的 `get_property` 顶部新增 `atom_vbus_online()`（读主线 `tcpm-source-psy-mt6360-tcpc.7.auto` ONLINE），离线时直接返回 `-ENODATA` 跳过 i2c，消除未插线启动时的 udev 2s×N 超时拖延。groomed Image.gz `bf976365…`、DTB `3bff9677…`、initramfs `671581a7…`；recovery `p2-image/atom-recovery-p3-v11.img` 134217728 B，sha256 `a92587c6fb73c4e6344b28a2ec7c4a68eb6c5313870fdda1a61a690b761bacac`，已只刷入 recovery 并回读一致（boot 未动），待用户手动重启验证：未插线应能快速进桌面，随后插充电器应触发 `mtk_charger_int_handler` 并开始 5V 充电。

## 11. P3 v11 实机与 v12 热插恢复

- v11 未插线启动实机（内核 `7.3.8-g78bb7f21bf56`，boot_id `e512b536-c454-42bd-a099-821998bd4663`，recovery `a92587c6…`）：成功亮屏进入桌面（无 VBUS 快速返回生效，不再黑屏拖延）。启动期 `xmusb350` 在 0.439s 读 vendor id 失败（rc=-6，未供电），但 probe 继续完成；12.55s `hard_reset_work` 在无供电状态下硬复位并读版本失败（chip_version=0000），15.6s `chip_update_work` 尝试更新缺固件、17.64s firmware bad。
- 随后用户插入 PC 数据线：tcpm ONLINE=1、`usb voltage_now=5000`（mV，来自 tcpm），但 18.4s `xmusb350_interrupt` 触发后 20.4/22.4s `xmusb350_get_charger_type` 读 `reg[0x11]` 仍失败（芯片热插后不响应 i2c），检测工作放弃 → `usb online=0`、`charger online=0`、`CT:0:0`，`battery current_now=7500`（7.5mA，基本未充），`mt6360-chg` status=Full、ICHG=2000000、CV=4350000、ICL=500000。用户所见 66%→88% 变化是 bms 电压估算 SOC 随电池电压变化（4.09V→4.33V），非真实充电进度。
- v12（提交 `aece0f27d`，CI `53166978155` kernel success、builtin-check PASS、publish-release skipped）：`xmusb350_hard_reset_work` 与 `xmusb350_chip_update_work` 在 `!atom_vbus_online()` 时直接返回（无供电不再复位/试升级）；`xmusb350_charger_type_det_work` 读 type 失败且 VBUS 在线时执行 `xmusb350_hard_reset()` 并 100ms 后重试，最多 3 次；补充 `atom_vbus_online()` 前向声明。Image.gz `0408fc9e…`、DTB `3bff9677…`、initramfs `671581a7…`；recovery `p2-image/atom-recovery-p3-v12.img` 134217728 B，sha256 `cf4ca4dbf459ece604711f0fc0147a2668d45c350570309d35a2203c2159a14c`，已只刷并回读一致（boot 未动），待用户手动重启验证热插检测。

## 12. P3 v12 带线实机：线程唤醒链路打通，JEITA 温度单位阻塞修复（v13）

- v12 带数据线启动实机（内核 `7.3.8-gaece0f27d227`，boot_id `3b48c954-24ae-4dd8-8b6e-d7efd9e3a2d4`，recovery `cf4ca4db…`）：xmusb350 probe 读到 vendor id（`rc=0`），0.337s 读到 charger type `0x03`（SDP）；11.28s 检测 type 3 → 桥接 `atom_chg_set_property(CHARGE_TYPE)` → `mtk_charger_int_handler` → `wake_up_charger` → 线程唤醒并持续 10s 轮询：11.60s `Vbat=4326,Ibat=7,I=0,VChr=5000,T=320,Soc=88:88,CT:1:0`，之后 21.85/32.09s 持续打印 `CT:1:1`；`mtk_is_charger_on plug in, type:1`、`mt6360_cc_enable_te: en=1`、`xmusb350_plug_in`、SwitchCharging2 运行。
- 未真正充电的直接原因：`[SW_JEITA] Battery Over high Temperature(60) !!`、`[BATTERY] bat_temp(319) out of range(too high)` → `_charger_manager_enable_charging en:0`、`mtk_switch_charging_do_charging: en:0`、`mt6360_cc_enable: en=0`、SwitchCharging2 进入 CHR_ERROR(6)；`mt6360-chg status=Not charging`、`input_current_limit=100000`、`constant_charge_current=2000000`、`constant_charge_voltage=4350000`、`battery current_now=5000µA`（系统功耗，不是充电电流）。单位根因：桥接 `battery_get_bat_temperature()` 返回 319（0.1°C），但 vendor JEITA/PE4 阈值（DT `temp_t4_thres=60`、`temp_t3_thres=48`、`max_charge_temp=60`）为 °C；主线 `battery/temp=31725` 为毫°C。
- v13（提交 `626f1bfc9` + 前向声明修正 `8d2e4bc02`，CI `53171694254` kernel success、builtin-check PASS）：桥接 bms psy `TEMP` 改为 `mainline m°C / 100`（保持 vendor bms 的 0.1°C 约定，31725→317）；`battery_get_bat_temperature()` 改为 `mainline m°C / 1000`（返回 °C，31725→31；读失败默认 25）。Image.gz `8c1975cf…`、DTB `3bff9677…`、initramfs `671581a7…`；recovery `p2-image/atom-recovery-p3-v13.img` 134217728 B，sha256 `8f49ed69af52a3b58c9e62088dbc4f5818d62328ec0f7a49e143ed2de5832d47`，已只刷并回读一致（boot 未动），待用户保持数据线插着手动重启验证：预期 JEITA 不再报过热，SwitchCharging2 开启充电并设置 ICHG/AICR/CV（PC SDP 应为 500mA 档；若为 DCP 则 1.5A/2A）。
- 子智能体分析报告：`analysis-v12/charging-takeover-path-analysis.md`（调用链完整，mt6360 后端 5V ops 齐全；指出 `mtk_switch_chr_cc` 的 Charger_Identify 二次读取失败会提前 return、`get_battery_capacity()` 读 battery.CAPACITY 恒 0、FFC 读 battery.FAST_CHARGE_CURRENT -EINVAL 仅影响 P4 等残余风险）；`analysis-v12/xmusb350-hotplug-analysis.md`（热插后 i2c 为 2s ETIMEDOUT 而非 NACK/地址错；原厂有 TCPC attach → charger_manager_enable_chg_type_det → xmusb350_enable_chg_type_det 主动探测路径，主线缺；v12 复位重试未持 i2c bus lock 且 100ms 过早；remove()/错误路径存在 UAF 与重复注册，unbind 会失联）。
- v12 热插（未插线进桌面后插线）实机仍失败：xmusb350 probe 无 VBUS 时 vendor id rc=-6；插线后 INT 触发但 reg0x11 读一直失败（含 3 次 reset-retry 至 30.38s），`usb/charger online=0`、`CT:0:0`。诊断 unbind 触发设备失联，用户长按回 Android。热插修复留待后续（参考分析报告方案 A/B/C）。

## 13. P3 v13 带线实机通过：SwitchCharging2 接管 5V 充电（PC SDP 500mA 档）

- v13 实机（内核 `7.3.8-g8d2e4bc02d04`，boot_id `97106ad3-86d5-4692-8dd7-b58b60285662`，recovery `8f49ed69…`，带 PC 数据线启动）：0.85s `[SW_JEITA] tmp:31 sm:5`；11.60s `mtk_is_charger_on plug in, type:1`、`mt6360_cc_enable_te: en=1`、`[SW_JEITA] Battery Normal Temperature between 15 and 48 !!`、`effective_fcc = 4000000`、`mt6360_cc_enable: en=1`；mt6360 寄存器 `ctrl2=0x1b ctrl3=0x22 ctrl4=0x6e ctrl7=0x10 ctrl9=0x3c stat=0xa2`。
- 充电状态：`mt6360-chg` status=Charging、charge_type=Fast、`constant_charge_current=500000`、`input_current_limit=500000`、`constant_charge_voltage=4450000`；`battery` status=Charging，11.60s 电流约 217.5mA、12.17s 230mA，持续运行至 83.64s 仍 `Vbat=4395,Ibat=235,I=0,VChr=5000,T=31,Soc=94:94,CT:1:1 hv:1 pd:0:0`，83s 采样 battery current=222.5mA、mt6360 参数不变。PC USB 口被 xmusb350 识别为 QC35_SDP（MTK STANDARD_HOST=1），按 `usb_charger_current=500000` 档运行，电池净充约 220mA。
- 结论：P3 的 vendor mt6360 charger_class 后端 + xmusb350 检测 + SwitchCharging2 5V 接管在“带线启动”条件下实机验证通过（SDP 500mA 档；未验证拔插热插、未验证 DCP/QC 档与小米充电器 5V 档）。遗留：未插线启动后热插 xmusb350 仍不响应（见 §11/§12 与分析报告）；这些留待 P4 前/中处理。

## 14. P3 补充：带线启动后的热插拔与小米充电宝 DCP 5V 充电

- 同一 v13 boot（boot_id `97106ad3-…`）中：165.7s 拔掉 PC 数据线 → `usb voltage_now=0`、`battery status=Discharging`、`mt6360-chg online=0/Discharging`；约 218.6s 插入小米充电宝 → xmusb350 读到 type `0x01`（QC35_DCP → MTK STANDARD_CHARGER=4），vendor 线程 `Vbat=4442,Ibat=322~327,I=0,VChr=5000,T=31,Soc=99:99,CT:4:4`；`charger_manager_set_prop_system_temp_level thermal_icl_ua=1600000`、`mt6360 cc_enable en=1`、`cv=4450000`、寄存器 `ctrl2=0x1b ctrl3=0x72 ctrl4=0x6e ctrl7=0x4c ctrl9=0x3c stat=0x62`，即 DCP 5V 档。用户看充电宝屏幕显示 5.1V/0.6A、手机屏显示“正在放电 99%”；日志显示 vendor 实际在充电（Ibat≈0.32A 因电池 4.44V 接近 CV 4.45V 而 taper），UI 的“正在放电”与 `battery` psy 状态/刷新时序待查。
- 约 240.7s 拔掉充电宝 → `charger_psy_event chr:4`、`usb vbus=0`、`Vbat=4335,Ibat=0,CT:4:4`，停止充电；随后约 80 秒放电期间用户看到电量 99%→88%→77%→75%→74%→72%→74% 大幅跳变，是 `bms` 按电池电压估算 SOC（空载/负载压差与内阻压降）导致，非真实库仑计变化。
- 约 324.39s 插回 PC 数据线 → xmusb350 再次 `INT OCCURED`、type `0x03`（SDP）→ `mtk_charger_int_handler` 唤醒 → `CT:1:4`→`CT:1:1`、`Vbat=4425,Ibat=495` 短暂后稳定 `Vbat=4396,Ibat≈232,VChr=5000,T=31,CT:1:1`，SDP 500mA 档恢复充电。结论：带线启动（芯片 probe 时已有 VBUS 并完成初始化）之后，拔插 PC/充电宝热插拔可正常工作；仅“无 VBUS 启动导致 xmusb350 probe 未初始化成功”时首次热插失败。
- 实测充电宝在 v13 下只进入 5V DCP 档（未升压）；原厂 Android 可升压到约 9V/16.2W（P0）。P4 需接入 HVDCP/QC/PE4/xm_pps 或标准 PPS 路径并配合 bq2597x 电荷泵。
- 更正（用户澄清 + 旧会话核对）：上述充电宝测试用的仍是同一根 **C-to-C 线**（旧会话：充电宝为 MiPPS、双 C 口线；原厂 Android P0 见 USB_DCP→USB_PD，电池侧 4.582V/3.541A≈16.2W，用户见充电宝 9.7V/2A）。v13 日志里的 xmusb350 type 0x01 按 vendor 枚举是 QC35_OCP（同样映射 STANDARD_CHARGER=4，DCP/OCP 类）——C-to-C 下主线 TCPM 已协商 PD，只是本树 DTS sink-pdos 只有 5V/2A，故 PD 合同被限在 5V；xmusb350 同时在 D+/D- 上报 OCP/DCP。p4-vendor 报告指出的“DCP 无 HVDCP 入口/PE4 未启用”适用于 USB-A QC 路线，不适用于 C-to-C PD 路线；C-to-C 高压走主线 TCPM（PD/PPS）或移植 vendor PD 层。

## 15. P4 v14：主线 TCPM 9V PD + PPS sink 能力

- 提交 `902c4a9e7`，CI `53175347133` kernel success、builtin-check PASS：DTS `mt6360_charger` 增加 `richtek,vinovp-microvolt = <11000000>`（驱动表 5.5/6.5/11/14.5V，选 11V），`connector` 的 sink-pdos 由 5V/2A 扩为 5V/2A + `PDO_FIXED(9000,2000,...)` + `PDO_PPS_APDO(3300,11000,2000)`；op-sink-microwatt 保持 10W。tcpm 的 PDO 选择会优先功率最高的匹配 fixed PDO，接入支持 9V fixed 的充电宝应自动升到 9V；PPS 需后续显式写 `online=2` 激活并写 `voltage_now`/`current_now`（µV/µA）。
- 产物：Image.gz `22217a69…`、DTB `0d6ed64d…`、initramfs `671581a7…`、recovery `p2-image/atom-recovery-p3-v14.img` 134217728 B sha256 `2cf9b412784c2c662fd0fb8ce55ea38b6fe0180fba80806ce19e90bcff127616`，已只刷并回读一致（boot 未动）。待实机：带 PC 线启动进 v14 后换 C-to-C 小米充电宝，观察 tcpm `voltage_now` 是否 9V、vendor 线程 VChr/Vbat/Ibat、mt6360 是否 Charging 且无 OVP。

## 16. P4 实机 v14：C-to-C 小米充电宝 9V PD 与标准 PPS 9.6V 实测通过（含 VBUS ADC）

- 启动：v14（内核 `7.3.8-g902c4a9e774c`，boot_id `ea085deb-8867-4e9b-b813-fc2a4638bf2a`）带 PC 数据线进入，`tcpm-source-psy-mt6360-tcpc.7.auto` 初始 ONLINE=1 VOLTAGE_NOW=5000000；vendor 线程正常 SDP 500mA。
- 9V 固定档（`/var/log/v14-watch.log`，1s 采样）：换同一 C-to-C 小米充电宝后，TCPM 状态统计为 V=0×9、V=5V/Imax=3A/Inow=3A×42、**V=9V/Imax=2A/Inow=2A×44**；9V 时 `USB_TYPE=C PD [PD_PPS] PD_SPR_AVS PD_PPS_SPR_AVS`，vendor 线程 `Vbat≈4.38~4.44V,Ibat≈5~387mA,VChr=9000,T=31,CT:4:4`，mt6360 `on=1 status=Charging/Full, ICL=1500000µA, ICHG=2000000µA, CV=4450000µV`，无 OVP；换回 PC 线恢复 SDP CT:1:1。
- PPS（`/var/log/pps-test.log`，脚本 pps-test3.sh，在 9V 稳定后自动执行；ADC 为 MT6360 IIO `vbusdiv2` raw×2500µV/LSB）：
  - 9V 固定档：tcpm ONLINE=1 VOLTAGE_NOW=9000000 CURRENT_MAX=2000000，**ADC 8962mV**
  - `echo 2 > online` rc=0 → ONLINE=2，CURRENT_MAX=5000000，CURRENT_NOW=2000000，ADC 8967mV
  - `echo 9600000 > voltage_now` rc=0 → VOLTAGE_NOW=9600000，**ADC 9572mV（2s）/9575mV（4s）**；充电宝屏显约 9.7V，与 ADC 吻合
  - `echo 1500000 > current_now` rc=0 → CURRENT_NOW=1500000，ADC 9575mV，保持 6s 仍 9575mV；`battery current=7.5mA voltage=4.36375V status=Full`，mt6360 ICL=1.5A ICHG=2A CV=4.45V（电池近满，电流小属 CV 截止）
  - `echo 1 > online` rc=0 → ONLINE=1 VOLTAGE_NOW=9000000 CURRENT_MAX=2000000，ADC 8967mV
- 结论：主线 TCPM 标准 PD/PPS 路径在 v14 上从协议到物理层均已实机成立（8.96V 固定 9V → 9.575V PPS，无 OVP）；PPS 仅显式写 sysfs 时升压。**电池仍由 MT6360 开关充电承接，bq2597x 电荷泵尚未启用**，需要下一步解只读门控并加安全互锁/保护后验证 2:1 直充。
- 另：vendor `xmusb350.c` type 0x01 实为 QC35_OCP；C-to-C 下 PD 走主线 TCPM，xmusb350 同时报 OCP/DCP 映射 STANDARD_CHARGER 仅影响 vendor 5V/电流表。

## 17. P4 v14 续：MiPPS 10V/2.25A 档经主线标准 PPS 实测通过

- 用户说明充电宝为小米私有 MiPPS（10V/2.25A≈22.5W 档），此前 9.6V 只是标准 PPS 中间值。
- 在 9V 固定档上写 `online=2`（rc=0）后，源端 APDO 参数经 `tcpm-source-psy` 读回：`voltage_min=5000000µV（5.0V）`、`voltage_max=11000000µV（11.0V）`、`current_max=5000000µA（5A）`；`ONLINE=2`、`CURRENT_MAX=5000000`、`CURRENT_NOW=2000000`。
- 写 `voltage_now=10000000` rc=0 → `VOLTAGE_NOW=10000000`；写 `current_now=2250000` rc=0 → `CURRENT_NOW=2250000`；连续 5–6 秒读回稳定 10.0V/2.25A（`/var/log/pps-test.log`，脚本 pps-test4/5）。
- VBUS 实测（MT6360 ADC）：10V 档时 `vbusdiv2` 返回 0（超过其 10V 量程/溢出，驱动未做饱和处理），改用 `vbusdiv5`（`in_voltage1_raw=1595/1591 ×6250µV`）实测 **9968mV（2s）/ 9943mV（3s）/ 9968mV（2.25A 后与 LATE）**；充电宝屏显 10.1V/0.2A，吻合。回退 `online=1` rc=0 后 tcpm 回 `9000000/2000000`，`vbusdiv5=8943mV`、`vbusdiv2=8950mV`（9V 档时两通道均正常）。
- 电池侧：全程近满电 `battery Full`（电流约 7.5mA~0.2A 级），mt6360 `ICL=1500000µA、ICHG=2000000µA、CV=4450000µV`，未触发 OVP；bq2597x 仍只读 `status=Unknown/present=0`，未参与充电。其 `ti_bus_voltage` 在 9V/10V 下仍固定报 4858mV（只读探测未刷新 ADC），不能作高压 VBUS 实测依据。
- 结论：Xiaomi MiPPS 的 10V/2.25A 档位**可经主线 TCPM 标准 PPS APDO 请求直接达成**（无需 vendor xm_pps/PE4 私有协议层）；协议合同与物理 VBUS≈9.95V 已验证。22.5W 实际大电流尚未验证（需较低电量 + 启用电荷泵 bq2597x 直充）；当前仍为 mt6360 开关充电，最大约 15W 输入档（ICL 1.5A×10V）但电池满电仅小电流。

## 18. P4 v15 阶段 1：bq2597x 解除只读并强制安全初始化（已烧录 recovery，未实机）

- 目标：只解除只读执行完整芯片初始化与保护写入，但绝不允许电荷泵使能（阶段 1）；实机确认寄存器/保护/ADC 读数与现有 9V/PPS 充电不受影响后再做阶段 2 受控启泵。
- 提交：`9781e7e9b`（首次构建 CI `53179684722` kernel failure：`pump_enable_store` 用了需要局部变量 bq 的 bq_err 宏，已补 `dev_get_drvdata(dev)`）；修复提交 `84f98e736`，CI `53180593754` kernel success、builtin-check PASS。
- `bq2597x_charger.c`：readonly=false 时 probe 前/init_device 后均调用新增 `bq2597x_force_charge_off()`（写 CHG_EN=0 并回读 REG0x0C bit7=0，失败重试 3 次，仍失败则 probe 失败）；suspend/remove/shutdown 在关 ADC 前强制 CHG_EN=0；阶段 1 不申请 IRQ；`registers` 改 0444、store 恒 -EPERM；`charging_enabled=1` 返回 -EPERM、写 0 走 force off；PRESENT/TI_SET_BUS_PROTECTION_FOR_QC3/TI_CHARGE_MODE 被拒；新增 `pump_enable`（写 1 返回 -EOPNOTSUPP，写 0 仅日志）与 `pump_status`（`inactive stage1`）；导出 `bq2597x_pump_active()` 恒 false；debugfs 创建失败不致命；删除不再使用的 set_bus_protection/set_present。未改 init_device/init_protection/init_adc 内容（保护阈值与 disable 项仍按原 vendor DT）。
- `mt6360_charger.c`：`mt6360_cc_enable()` 在 `en && bq2597x_pump_active()` 时返回 -EBUSY（阶段 1 恒 false，行为不变；阶段 2 防 vendor 线程每 10s 重开 MT6360）。
- DTS：仅删除 bq2597x 节点 `ti,read-only-probe;` 一行并更新注释；`bat-therm/bus-therm/die-therm-disable`、`bat-ovp-alarm-disable` 及阈值仍保持 vendor 原值（阶段 2 前必须收紧）。
- 产物：Image.gz `96836a6980fcf70b531b208c8ec9355f85e122e5fcda3177798796fdc1558b5c`、DTB `b6420df8dc46143a7e407049bdce70cdbfc83ff359a9035f6b0f3c3302a55035`、recovery `p2-image/atom-recovery-v15.img` 134217728B sha256 `70b8a36642b3f40221e2043f742fed0258f0b32d7ee4d79865356ef99515876e`。经 Android dd 写入 recovery 并回读一致，boot 仍 `b600ed30ce3e4e4c4eddb462e73841fbd41fb269a1bc84ce4dd59ed3cb2c1a4c` 未动；手机已重启回 Android。
- 待实机验收（用户手动重启进 Arch）：① dmesg 不再有 read-only skip、出现 bq2597x init/probe successfully Part Num:0、无 i2c 写失败/Oops/RCU stall；② `cat /sys/bus/i2c/devices/9-0066/registers`：REG0x0C bit7=0、REG0x0B bit2=1、REG0x00/0x01/0x02/0x03/0x06/0x07/0x08/0x09/0x0F/0x12/0x14/0x15/0x28-0x2C 与报告 §4.2 期待值比对；③ `charging_enabled=0`、写 1 返回 -EPERM；`pump_enable=1` 返回 EOPNOTSUPP、`pump_status=inactive stage1`；④ MT6360 5V/9V/PPS 充电与拔出回退仍正常，无 IRQ 风暴；⑤ 记录 `ti_bus_voltage/ti_bus_current/ti_battery_*` 是否刷新（与 MT6360 ADC 对比）。阶段 1 通过前不得进入阶段 2 启泵。
- 未解决/阶段 2 前置：收紧 bq DTS 硬件保护（die-therm-disable、bat-ovp-alarm-disable、bus ovp/ocp、bat ocp 阈值按报告 §4.1-D）；移除/限制 debugfs `skip_reads/skip_writes` 调试写口；实现 pump_start/stop/monitor 与 TCPM/the battery 检查（2×VBAT+300mV 动态窗口、5s 超时、100ms 监控、故障停泵回退 MT6360）。

## 19. v15 阶段 1 实机验收 PASS（2027-01-02）

- 实机：内核 `7.3.8-g84f98e736b3c`，boot_id `0c154143-ad68-46b9-b087-58aef2053dca`，PC 数据线接入。
- 初始化与保护：dmesg `bq2597x_parse_dt: read-only probe = 0`；`bq2597x_init_protection` 依次 enable/disable 并通过日志报告成功；probe successfully Part Num:0；无 i2c 错、无 Oops/RCU stall。`/proc/interrupts` 无 bq 条目（阶段 1 未申请 IRQ；probe 内 `INT OCCURED` 为 `determine_initial_status()` 直接调用中断函数一次）。
- 寄存器只读回读（实际设备路径 `/sys/bus/i2c/devices/3-0066/`，本轮 i2c 适配器号为 3）：`Reg[00..]`: 00=0x2a, 01=0xa7, 02=0x32, 03=0x28, 04=0x80, 05=0x1b, 06=0x79, 07=0x64, 08=0x0b, 09=0x46, 0A=0x20, **0B=0x44（bit2=1, bit7=0）**, **0C=0x07（bit7=0，CHG_EN=0；bits2-0=1 对应 therm disable）**, 0D=0x06, 0E=0x00, 0F=0xc9, 10=0x00, 11=0x00, **12=0x47**, 14=0xa8, 15=0x27, 28=0x15, 29=0x15, 2A=0xe6, 2B=0xf2, 2C=0x00, 2D=0x00, 2E=0x08。与报告 §2.2 推导期望逐项一致（01=0xa7 为 bat-ovp-alarm-disable 原样）。
- 写入拒绝：`/sys/bus/i2c/devices/3-0066/pump_status` = `inactive stage1`；`echo 1 > pump_enable` 返回 rc=1（EOPNOTSUPP）；`echo 1 > /sys/class/power_supply/bq2597x-standalone/charging_enabled` 返回 rc=1（EPERM）；`charging_enabled` 仍为 0。
- ADC 刷新：`ti_bus_voltage=4769mV, ti_bus_current=0, ti_battery_voltage=4002mV, ti_battery_current=194mA`（PC 5V 时，与主电量计同向），`ti_alarm_status=0, ti_fault_status=0`。
- 9V 回归（C-to-C 小米充电宝固定 9V/2A，`/var/log/v15-watch.log`）：TCPM 16 次采样 `VOLTAGE_NOW=9000000 CURRENT_MAX=2000000`；MT6360 `status=Charging, ICL 500mA→1500000mA, ICHG 500mA→2000000µA, CV=4450000`，电池 `current_now=1952500µA`（约 1.95A）、`voltage≈4.34V`；bq2597x 全程 `en=0`、`ti_bus_current=0`（泵未参与）、`ti_bus_voltage≈8773–8928mV`、`ti_battery_current≈1853mA`、`alarm=0 fault=0`；用户见充电宝屏显 9.1V/1.2A。回 PC 后 tcpm 回 5V/3A、MT6360 回 500mA 档。
- 结论：阶段 1 PASS。泵安全禁用、初始化/保护寄存器正确、ADC 与状态可用于阶段 2 监控，9V MT6360 路线无回归。可进入阶段 2（受控启泵）：先收紧 DTS 保护与移除 debugfs skip_* 写口，再实现 pump_start/stop/monitor 与 MT6360 互锁；实测仍需从近满电小电流短时 5s 开始。

## 20. P4 v16 阶段 2：受控启泵实现、保护收紧与 recovery 烧录（未实机启泵）

- 提交：`416a72965` power: bq2597x: add guarded charge-pump control；`788839bb5` power: ti_bomb: add mediatek charger include path；`5dcc7d185` power: bq2597x: include platform_device header。CI：`53252779693` kernel failure（缺 mt-plat/charger_class.h 的 include 路径）；`53253509607` kernel failure（`struct platform_device` 未定义，缺 linux/platform_device.h）；`53254292151` **kernel success、builtin-check PASS**。
- 产物：Image.gz `021dce99e9cb6fb9e856f4301e80e2396b6fc4582dcf51b1d21aa22813877cfe`、DTB `c8354fa07626f207f8a12652cd02cd93706252670c6483cd0ff0ad6e2083a9a1`、recovery `p2-image/atom-recovery-v16.img` 134217728B sha256 `7b824c724db2689f17dae413de99a279213d996a152d015a7a482ad849df3b03`。已从 Android adb push 后 dd 写入 recovery 并回读一致，boot `b600ed30…2c1a4c` 未动；临时文件已清，手机重启回 Android（检查时电量 71%、3864mV、30.7°C，USB powered）。
- `bq2597x_charger.c`：`bq2597x_pump_active()` 改为真实原子状态；新增 `pump_enable`（写 1 调 `bq2597x_pump_start`，写 0 调 `bq2597x_pump_stop`）与 `pump_status`（armed/active/elapsed/reason）；启动检查：not readonly、pump_armed、未 suspend、TCPM dynamic find（of_find_compatible_node "mediatek,mt6360-tcpc" → platform dev → `tcpm-source-psy-<dev>`）ONLINE==2、VOLTAGE_NOW>0、BQ ADC VBAT 3300–4430mV、VBUS ≤10000mV 且在 `[2×VBAT+250-20, 2×VBAT+400+20]`、|VBUS-TCPM合同|≤300mV、battery TEMP 15000–45000 毫摄氏度、raw REG0x0C bit7=0 且 REG0x10/0x11=0；随后置 `pump_active` 互锁→`charger_dev_enable(primary_chg,false)`→等 20ms→再读 CHG_EN=0→`bq2597x_enable_charge(true)` 并回读 bit7=1→5000ms deadline + `schedule_delayed_work(100ms)`。
- monitor 每 100ms：超时、i2c_err、chg_en_off、fault、temp_err/temp、bus_ovp(VBUS>10050mV)、bus_window(`VBUS<2×VBAT+200` 或 `>2×VBAT+550`)、ibus_ocp(IBUS>1600mA)、ibat_ocp(IBAT>2000mA) 任一命中→`pump_stop_locked`；正常日志首拍后限速 ≥500ms。
- `pump_stop_locked`：写 CHG_EN=0（重试 3 次）并确认 bit7=0 后才清 `pump_active`；随后 `charger_dev_enable(primary_chg,true)`（失败重试一次，vendor 线程后续也会恢复），日志记录 reason/起止时间/VBAT/VBUS/IBAT/IBUS/TEMP 快照；stop 失败保持互锁 true 并保留 monitor 每 100ms 重试，不恢复 MT6360。suspend/shutdown/remove 均先 pump_stop（不重排）；resume 不重新启泵。probe 在 sysfs 注册成功后置 `pump_armed=true`（默认不启泵）；`charging_enabled=1` 仍返回 -EPERM，`registers` 0444 只读；删除 debugfs `skip_reads`/`skip_writes` 写口。
- `mt6360_charger.c`：新增 `mt6360_pump_blocks_current()`（IS_ENABLED(MTK_CHARGER_BOMB)&&IS_REACHABLE(BQ2597X_CHARGE_PUMP) 时读 `bq2597x_pump_active()`）；`mt6360_charger_set_ichg()` 与 `mt6360_charger_set_aicr()` 在泵 active 时返回 -EBUSY，保持寄存器值；阶段 1 的 `mt6360_cc_enable()` active 时拒绝 en=1 互锁保留。
- DTS `bq2597x-standalone@66`：删除 `bat-ovp-alarm-disable`、`die-therm-disable`；保留 `bat-therm-disable`/`bus-therm-disable`（外部 TS 网络未核实，软件用 battery TEMP 与监控兜底）和 bat-ucp-disable；阈值：bat-ocp 7000→4000，bat-ocp-alarm 6000→3000，bus-ovp 12000→11000，bus-ovp-alarm 11000→10500（驱动编码 (10500-6000)/50=0x5A；比报告建议 10000 留 0.5V 以兼容 10.0V PPS 上限），bus-ocp 3750→2000，bus-ocp-alarm 3500→1700；其余阈值、ac-ovp、sense=5 不变。按驱动常量核算预期寄存器：REG0x02=0x14、0x03=0x0A、0x06=0x65、0x07=0x5A、0x08=0x04、0x09=0x22、REG0x0C bit0=0（die-therm 启用）、bit1/2=1（bat/bus therm 仍禁用）。
- 待实机首测（v16）：确认启动 probe 正常、新保护寄存器回读符合预期（尤其 die-therm 启用不误报 fault）；PPS 激活后按 VBAT 计算 VBUS 目标（约 2×VBAT+300mV，20mV 对齐，≥10W 功率门槛）写 voltage_now/current_now，再 `echo 1 > /sys/bus/i2c/devices/3-0066/pump_enable`；5s 内观察 CHG_EN、VBUS/VBAT/IBUS/IBAT、MT6360 互锁，随后自动停泵回退；当前电量 71%（3864mV，对应 VBUS≈8.0V）可做功能短测但建议先充至更高电量做近满电低电流首测。

## 21. v16/v17：v15 阶段1 实机 PASS 后的受控启泵尝试与 TCPM detach 修复（2027-01-02）

- **v16 实机拒绝路径验证 PASS（两次）**：PPS 合同建立成功后，`pump_start` 的 2×VBAT 电压窗口门在条件不满足时正确拒绝（-ERANGE），CHG_EN 零写入、fault=0：第一次 PPS 9.0V vs VBAT=4419mV（窗口 [9088,9238]）；第二次动态目标 9040mV vs 现场重读 VBAT=4397mV（窗口 [9044,9194] vs 实测 8975）。近满电池 MT6360 Full/Charging 脉冲补电使 bq ADC VBAT 摆动 4.36–4.44V（±35mV），单次读数无法满足 ±20mV 启动容差——近满电启泵需先静默 MT6360，功率验证应在中电量（VBAT 3.8–4.0V）进行。
- **TCPM detach 失明 bug（子智能体根因分析，已修复）**：PPS 会话结束后源端拔出，TCPM 对后续任何接入永久失明（online=0/vbus=0、dmesg 无 attach/detach、typec 角色停留旧值），仅重启恢复。根因：运行期芯片重初始化（`tcpm_tcpc_reset`→`tcpci_init`，触发于 POWER_STATUS_MASK==0xff 被判为芯片复位）后，MT6360 vendor init 的 SWRESET+`ALERT_MASK=0` 未被恢复流程写回芯片，PD_IRQB 从此不触发。修复（`637bd0260`）：`tcpci_init` 尾部改为 `return tcpci_write16(tcpci, TCPC_ALERT_MASK, reg)`（每次 re-init 重写芯片侧 mask）；`tcpci_irq` 的 POWER_STATUS_MASK 读取加返回值检查（失败返回 IRQ_NONE，防止 I2C 错误残留值误触发复位链）。另确认启动日志 `Failed to register tcpci port` 为首次 probe 的 -EPROBE_DEFER（mtu3 role switch 未就绪），二次 probe 静默成功，良性。验证观测点：debugfs tcpm log、/proc/interrupts pio-25 计数、TCPC_POWER_STATUS_MASK 寄存器。
- **泵闭环降档（`a7a34540f`）**：monitor 每 500ms 按实时 VBAT 重算 `2×VBAT+300mV`（20mV 对齐，钳制 ≤10000mV），与合同差 ≥20mV 时经 `power_supply_set_property` 调整 TCPM PPS 电压并记录新合同；调整后 400ms 宽限期跳过 bus_window 判据（bus_ovp 10050mV 仍强制）；连续 8 次调整未收敛（`adjust_stuck`）或 PPS 写失败（`tcpm_lost`）停泵回退。pump_start 在互锁后重新获取 TCPM 引用，stop 时释放；解决充电中 VBAT 上升导致的长测试 bus_window 误停。
- **v17 构建**：CI `53267275972` kernel success/builtin-check PASS（提交 `a7a34540f`+`637bd0260`）；Image.gz `e8085ad3…5b6`、DTB `c8354fa0…a1`（与 v16 相同）；recovery `p2-image/atom-recovery-v17.img` sha256 `c62777b08c21550f66dea143836ccd08ef4055a190dc82eae8bd8c26dd3df309` 已从 Android adb 刷入回读一致，boot `b600ed30…2c1a4c` 未动。启泵首测（v17）待用户放电至 50% 以下后进行：进 Arch → 复用 v3 脚本（检测充电宝→online=2→按稳定 VBAT 动态请求→pump_enable 5s 受控）→ 拔线回 PC 验证 TCPM 重接入修复。

## 22. v17/v18：泵首次真实导通（1278mA/276ms 安全演练）与闭环硬化（2027-01-02）

- **TCPM detach 修复实机回归 PASS**：v17 boot（`2226c90e…`）PPS 8.26V 会话结束后拔线，TCPM 1 秒内重新识别新源（9V 固定档），PC 线重插后正常识别 5V/3A，全程无重启——`637bd0260` 修复生效。
- **线压降发现**：充电宝 PPS 输出在自身端口调压，1.4A 负载下手机侧 VBUS 恒等于合同 −280mV（线缆+连接器 IR drop）。泵启动窗口必须按合同补偿压降（v6 脚本：目标 = 2×VBAT+300+实测 sag，自适应学习，ATT2 即收敛：合同 9100mV → 手机侧 8861mV 落入窗口 [8760,8950]）。
- **泵首次真实导通（v17，441.76s）**：`pump started: contract=9100mV VBAT=4265mV VBUS=8861mV IBAT=1856mA`；MT6360 被互锁关闭（Not charging）；monitor 106ms 采样 **`CHG_EN=1 VBUS=9032mV IBAT=1278mA IBUS=68mA`**——泵真实向电池灌入 1.28A。
- **276ms 安全演练 PASS**：monitor 第二周期读到芯片自关 CHG_EN（`chg_en_off`，REG0x0C=0x06，硬件侧动作）→ 立即停泵回退：CHG_EN=0 确认、互锁解除、MT6360 恢复充电（1.85A），全程 276ms，电池/系统无损。触发原因：MT6360→泵切换瞬间 VBAT ADC 读到 4049mV 离群值（真实 ~4.25V），闭环第一拍据此将合同一步从 9100 猛降至 8380mV（-720mV），泵失去输入余量掉闸。
- **闭环硬化（`8ebe980f8`）**：切换后 500ms 内不调整；VBAT 需两次一致读数（差 ≤50mV）才动作；单步合同变化钳制 ±60mV；`adjust_stuck`（8 次）/`tcpm_lost`/`chg_en_off` 等停泵路径不变。
- **v18 构建**：CI `53308993269` kernel success/builtin-check PASS；recovery `p2-image/atom-recovery-v18.img` sha256 `ab73b0b4b497e645028ad57c0bdbe7b1fce5c7505301b7ff1d75450f0f92f295` 已刷入回读一致，boot `b600ed30…2c1a4c` 未动。下次实测预期：启动后 monitor 应逐步（每步 ≤60mV）把合同向 2×VBAT+300+线降方向收敛并稳定运行至 5s 超时；观察 IBAT 是否 >1.5A、VBUS/温度、PPS 续约是否稳定。

## 23. v19–v23：闭环逐轮收敛与 IBAT 分档放开（2027-01-03 凌晨）

五轮实机迭代（v19 grace 600ms → v21 动态 sag+450mV 目标+defer 修复 → v22 IBAT 2800mA → v23 间隔 400ms+余量 200mV），泵存活时间 214ms → 652ms → 324ms(OCP) → 936ms，每轮失败根因各不相同且均已修复：

- **v19（grace）**：ATT1 一次收敛（合同 8940mV），652ms IBAT=1052mA 被 bus_window 停——切换瞬态后窗口判据恢复过早。
- **v20（启动 grace+首步 200mV）**：VBAT=3.842V 理想低电量，ATT1 一次收敛（8240mV），652ms IBAT=938mA 仍 bus_window——发现闭环**从未触发**：目标 2×VBAT+300 漏了线压降（sag≈120mV），且 defer 也消耗 500ms 调整间隔，VBAT 单调爬升下两次一致读数永远无法满足，闭环死锁。修复（`137410cb5`+`39f45c090`）：动态 sag（contract−vbus 钳制 50–500mV）纳入目标+150mV 余量（目标=2×VBAT+450+sag）；last_adj 仅在实际调整成功时更新。
- **v21（闭环修复，IBAT 2000mA）**：ATT2 成功（sag 自学习 241mV 与上轮 280 不同——线缆/接触状态影响压降），泵 323ms 冲到 **IBAT=2005mA/IBUS=1082mA（电池侧 8.4W、输入 9.4W）**，被自研软件 OCP（2000mA）按设计拦停——IBAT 过流保护实战验证 PASS，1.5A 目标超额达成。分档放开决策：按原厂 bq2597x bat-ocp 7A 与 22.5W 目标（IBAT≈4.5A），2000→2800（`3c6c10ecb`）→后续 3600/4500 逐步验证。
- **v22（IBAT 2800mA）**：**闭环首次点火成功**：490ms `PPS adjusted 8460 -> 8660mV (VBAT=4064mV)`（+200mV 首步），IBAT=1321mA 稳定运行至 936ms，最后 36mV 差距 bus_window——VBAT 爬升 ~260mV/s，500ms 间隔内余量消耗 260mV 恰超 250mV 余量。微调（`d84bf2506`）：间隔 500→400ms、余量 150→200mV（余量 300mV > 消耗 208mV）。
- **v23（`d84bf2506`，recovery `436099ea26f2369cafbb13040d4f2ed3a96ed33888e5ea6f5f606049a408121e`，CI `53332042565` success）已打包未刷入**：预期泵带闭环跟踪（首拍 ~400ms、每 400ms 一拍）稳定运行至 5s 超时，IBAT 上探 2800mA；通过后继续 IBAT/IBUS 分档与 10V/2.25A 目标档。
- 观察要点：sag 随线缆/接触状态在 151–280mV 波动（脚本已自适应）；互锁拦截 `mt6360_cc_enable: blocked by bq pump` 每轮复现；全程 FAULT/FLAG=0x00、温度 31–33°C、MT6360 恢复正常。
