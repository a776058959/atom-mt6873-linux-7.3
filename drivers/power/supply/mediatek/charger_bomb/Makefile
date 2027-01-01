subdir-ccflags-y += -I$(srctree)/drivers/power/supply/mediatek/include

obj-$(CONFIG_MTK_CHARGER_BOMB) += charger_class.o adapter_class.o \
	mtk_charger.o mtk_switch_charging.o mtk_switch_charging2.o \
	mtk_pdc.o mtk_pdc_intf.o mtk_pe40.o mtk_pe40_intf.o \
	mtk_chg_type_det.o mtk_linear_charging.o mtk_intf.o \
	mtk_pd_adapter.o prop_chgalgo_class.o charger_psy_bridge.o
obj-$(CONFIG_XMUSB350_DET_CHG) += xmusb350.o charger_bomb_compat.o
