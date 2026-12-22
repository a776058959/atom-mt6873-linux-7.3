# 剩余 21 个冲突补丁：分类与上机优先级

> **历史快照（2026-12-15 早期 bring-up）**：本页分类只用于追溯当时的补丁迁移过程，不代表当前 `main`。当前验收状态见 [STATUS.md](STATUS.md) 与根 [README.md](../README.md)。

基线 7.3.8 上，非 CPU/GPU/触控的 80 个候选补丁现状：

- 直接干净应用：32（commit d1d713ba2）
- 前置落地后连锁应用：27（commit 3dac81097）→ 合计 **59 / 80**
- 仍冲突：**21**

## 仍冲突的 21 个

| 组 | 补丁 | 功能 | 上机前要不要 |
|---|---|---|---|
| pinctrl | 0005 | mt6873 pinctrl 驱动（0004 binding 已进） | **要**，GPIO 管脚复用全靠它 |
| USB PHY | 0011 0017 0018 | tphy binding、VUSB10、强制 U2 session | **要**，USB 口依赖 |
| pmdomain | 0019 0022 0027 | conn 域、dis 域、忽略 disp bus prot ack | **要**，显示/连接域上电 |
| DSI PHY | 0028 0074 | mipi-tx 驱动、restore lptx lanes | **要**，面板出图 |
| drm 显示 | 0030 0072 | panel hs rate、ULPS 序列 | 要（显示链路） |
| 面板 | 0066 0067 0068 0071 0089 | init keys 包裹、LK init 序列、suspend 保电源、post-enable 读、full power cycle | 要（显示点亮/休眠恢复） |
| 时钟 | 0070 | i2c6 时钟 | 看外设 |
| 调试/诊断 | 0024 0043 0047 0065 | pmdomain 打日志、drm dump、diag、resume debug | **可后置**，纯诊断 |

## 判断

- **必须补的（核心起动链）**：0005、0011/0017/0018、0019/0022/0027、0028/0074、0030/0072、0066/0067/0068/0071/0089 —— 共 **16 个**
- **可后置的**：0024、0043、0047、0065 —— 4 个纯调试
- **看情况**：0070（i2c6）—— 1 个

冲突原因集中在 7.3 里这些文件上下文有变化：
`drivers/pinctrl/mediatek/Kconfig`、`drivers/phy/mediatek/phy-mtk-tphy.c`、
`drivers/pmdomain/mediatek/*`、`drivers/gpu/drm/mediatek/mtk_dsi.c`、
`drivers/gpu/drm/panel/panel-samsung-s6e8fc01.c`、`drivers/clk/mediatek/clk-mt6873.c`。

大批补丁是「面板 init / 休眠恢复」系列，砍掉会让 7.3 上显示点不亮或睡下去醒不来——
所以 16 个核心前置必须手工重定位（改 pristine 后 diff 重新生成 hunk，不手改 @@）。
