# Stage15 编译探针 Round 01

- CI run: <https://github.com/a776058959/atom-mt6873-linux-7.3/actions/runs/50803118648>
- Commit: `cf2e1ab9745ae0b8f45b59e7e980a0a59c0558ae`
- Kernel: `7.3.8-g6ef6f76b0569-dirty`（7.3.8 + 当前分支继承的 81 个既有补丁）
- 配置确认：`CONFIG_MODULES=y`、`CONFIG_NET=y`、`CONFIG_CFG80211=y`、`CONFIG_CFG80211_WEXT=y`、`CONFIG_RFKILL=y`。
- `modules_prepare` 成功；诊断产物：`D:\AAPP\wifi-port\ci-artifacts\run-50803118648`（本地解包目录）。

## 结果

| 模块 | 退出码 | 日志行数 | 结论 |
|---|---:|---:|---|
| `wmt_chrdev_wifi` / `wmt_cdev_wifi.c` | 2 | 65 | 只有一个阻塞错误：7.3 的 `class_create(const char *name)` 不接受旧 `THIS_MODULE` 参数 |
| `wmt_drv` | 2 | 785 | 多个独立缺头/旧 API；本轮日志含 vendor `-Werror` 放大的旧警告，需下一轮用 `-Wno-error` 去噪 |
| `wlan_drv_gen4m` | 2 | 5298 | 大量错误/警告；先按模式归类，不做盲改 |

## 已确认的首要诊断

### adaptor（最小模块）

- `wlan/adaptor/wmt_cdev_wifi.c:730:25: error: too many arguments to function 'class_create'; expected 1, have 2`
- 7.3 `include/linux/device/class.h:226`：`struct class * __must_check class_create(const char *name);`
- Round 02 已改为 `class_create("wmtWifi")`，保持设备名及后续 `device_create` 行为不变。

### wmt_drv

- `common_detect/wmt_gpio.h:19`、`common_main/platform/mtk_wcn_consys_hw.c:45`：`fatal error: linux/of_gpio.h: No such file or directory`。7.3 对应接口在 `linux/of.h` 的 GPIO 描述符 API 或 `linux/gpio/consumer.h`，需核对源码实际调用的旧接口后迁移。
- `common_main/linux/include/osal.h:407`：`struct timeval` 不再由当前内核头提供；其声明及实现需用现代时间结构重写。
- `common_main/core/include/btm_core.h:25` / `stp_btif.h:18`：`mtk_btif_exp.h` 缺失。首轮意图关闭 BTIF 编译分支，但头文件仍无条件包含；这是源码传递依赖，需按实际条件编译关系处理，不能仅靠 Makefile 变量宣称已裁掉。
- 其余日志里的 `missing-prototypes`、`old-style-declaration` 等带 `[-Werror]` 的项目多为 vendor 编译选项放大的旧警告；Round 02 用模块级 `-Wno-error` 去噪，只保留真正阻断语义。

### wlan_drv_gen4m（仅初步归类）

- `struct timeval`/`timeval` 声明在 `gl_kal.h:1828`、`hif_pdma.h:369`、`osal.h:407` 触发约 92 个对象包含点的连锁错误，属于可集中处理的兼容层问题；`gl_kal.h:1012` 的时间宏同样缺类型。
- `include/mgmt/rsn.h:111: 'WLAN_AKM_SUITE_OWE' redefined`：vendor 私有枚举/宏与 7.3 内核头发生命名冲突，需限定命名空间，不能改变位值。
- `gl_kal.h:861` 的 `strncpy` 隐式声明提示相关头路径/声明缺失，需定位后修正包含。
- `os/linux/plat/mt6873/plat_priv.c:20: fatal error: soc/mediatek/emi.h`：vendor EMI 头缺失；首版不启用 vendor EMI 代码时仍需把该文件分支改为 7.3 可编译配置，不能假造 EMI 实现。
- `kal_pdma.c:981` 的 `ioremap_nocache` 已移除；`del_timer_sync` 等也从当前包含链缺失，属于 `linux/io.h`、`linux/timer.h` 与 timer API 迁移。
- `axi.c:860`：`platform_driver.remove` 在 7.3 返回 `void`，旧 `int` 回调需改签名；`hifAxiRemove` 原型亦需统一。
- `hal_pdma.c`：`from_timer`、`sched_clock`、`struct timeval` 等旧 API 或包含缺失，需要逐个按实际调用语义替换。

## Round 02 的目标

1. 验证 `wmt_chrdev_wifi` 在 7.3.8 产出一个可链接对象/模块；因 WMT 尚未编过，modpost 的 `mtk_wcn_*` 未解析符号单独列出，不算通过全栈链接。
2. 用 `-Wno-error` 重新采集 `wmt_drv`、`gen4m` 的真实 error（不是 warning）；根据结果先补可安全抽取的真实 vendor 头，再做首轮 API 迁移。
3. 本轮只是离线编译诊断，未生成刷机镜像、未改设备。
