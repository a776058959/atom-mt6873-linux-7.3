# MT6875 / atom vendor DTS references

Decompiled with dtc from the following images (never compiled directly; reference only):

| File | Source | Notes |
|---|---|---|
| vendor-base.dts | official V13.0.8.0 vendor-base.dtb (FDT 166575 B, sha256 prefix 492bc3074d42779e). Identical to OFRP prebuilt/dtb.img inner FDT. | base SoC + board tree used by the vendor 4.14 kernel |
| vendor-overlay-0.dts | official V13.0.8.0 images/dtbo.img (FDT 83780 B) | board overlay, 305 fragments |
| ofrp-dtbo.dts | OFRP ofrp_12.1 prebuilt/dtbo.img (FDT 87186 B) | community recovery overlay, diff vs official |

## Rewrite rules

- New mainline files: dts/mt6875.dtsi (SoC) + dts/mt6875-atom-usb.dts (board). No `#include "mt8192.dtsi"`.
- mt8192.dtsi / mt8192 board files are only a *syntax reference* for mainline bindings (how clock/reset/power-domain/gpio/irq are expressed).
- Data source of truth: vendor-base.dts for addresses/irqs/clocks; official overlay first, OFRP overlay second for board nodes.
- Anything mainline needs that is absent in vendor tree must be ported (driver/data from vendor kernel or old v6.18 patches), nodes are removed only as last resort.
- Our own symbols/files/compatibles use mt6875; upstream mt6873 code keeps upstream names.
