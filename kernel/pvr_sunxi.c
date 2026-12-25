// SPDX-License-Identifier: GPL-2.0-only OR MIT
/*
 * Allwinner A733 (sun60iw2) glue for drm/imagination.
 * The power up sequence follows the vendor's GPL/MIT rogue_km/services/system/rogue/rgx_sunxi/sunxi_platform.c
 * (sunxi_platform_init + sunxi_enable_clks_wrap + sunxi_secure_config).
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/reset.h>

#include <linux/moduleparam.h>

#include "pvr_sunxi.h"

static unsigned int pvr_sunxi_mhz = 600;
module_param_named(gpu_mhz, pvr_sunxi_mhz, uint, 0444);
MODULE_PARM_DESC(gpu_mhz, "A733 GPU core clock in MHz: 400/600/800/1008 (default: 600)");

#define SUNXI_PPU_GPU_CORE	0x07066000
#define SUNXI_GPU_CLK_REG	0x02002b20
#define SUNXI_SMC_GPU_HW_RST	(0x0a000000 + 0xb0)
#define SUNXI_GPU_DRM_CTRL	(0x01880000 + 0x14)
#define SUNXI_GPU_RATE		600000000UL

static const char * const sunxi_src_clks[] = {
	"clk_parent", "clk_800", "clk_600", "clk_400", "clk_300", "clk_200",
};

static void sunxi_wr(phys_addr_t addr, u32 val)
{
	void __iomem *p = ioremap(addr, 4);

	if (!p)
		return;
	writel(val, p);
	iounmap(p);
}

static void sunxi_setbit(phys_addr_t addr, u32 bit)
{
	void __iomem *p = ioremap(addr, 4);

	if (!p)
		return;
	writel(readl(p) | bit, p);
	iounmap(p);
}

bool pvr_sunxi_match(struct device *dev)
{
	return of_device_is_compatible(dev->of_node, "img,gpu");
}

int pvr_sunxi_power_on(struct device *dev)
{
	struct regulator *reg;
	struct reset_control *rst;
	struct clk *core, *bus, *c600;
	unsigned int i;
	int err;

	reg = devm_regulator_get_optional(dev, "gpu");
	if (!IS_ERR(reg)) {
		err = regulator_enable(reg);
		if (err)
			dev_warn(dev, "sunxi: failed to enable gpu-supply (%d)\n", err);
		else
			dev_info(dev, "sunxi: gpu-supply on, %d uV\n",
				 regulator_get_voltage(reg));
	} else {
		dev_warn(dev, "sunxi: no gpu-supply (%ld)\n", PTR_ERR(reg));
	}

	/* PPU: init (+0x20 = 0), then enable (0x8) */
	sunxi_wr(SUNXI_PPU_GPU_CORE + 0x20, 0x0);
	sunxi_wr(SUNXI_PPU_GPU_CORE, 0x8);

	for (i = 0; i < ARRAY_SIZE(sunxi_src_clks); i++) {
		struct clk *c = devm_clk_get_enabled(dev, sunxi_src_clks[i]);

		if (IS_ERR(c))
			dev_warn(dev, "sunxi: failed to get %s (%ld)\n",
				 sunxi_src_clks[i], PTR_ERR(c));
	}

	rst = devm_reset_control_get(dev, "reset_bus");
	if (IS_ERR(rst))
		return dev_err_probe(dev, PTR_ERR(rst), "sunxi: no reset_bus\n");
	err = reset_control_deassert(rst);
	if (err)
		return dev_err_probe(dev, err, "sunxi: reset_bus deassert\n");

	bus = devm_clk_get_enabled(dev, "clk_bus");
	if (IS_ERR(bus))
		return dev_err_probe(dev, PTR_ERR(bus), "sunxi: clk_bus\n");
	core = devm_clk_get_enabled(dev, "clk");
	if (IS_ERR(core))
		return dev_err_probe(dev, PTR_ERR(core), "sunxi: clk\n");

	/* vendor: bit 27 of the GPU_CLK register */
	sunxi_setbit(SUNXI_GPU_CLK_REG, BIT(27));

	/*
	 * vendor sunxiSetFrequency(): >800 MHz -> parent = clk_parent (pll-gpu) ve pll'in hizi;
	 * 800/600/400 -> ilgili sabit kaynak. Voltaj DT opp tablosundaki vfdefault degerleri
	 * (1008: 960 mV, 800: 840 mV, 600/400: 800 mV); voltaj saatten ONCE yukseltilir.
	 */
	{
		unsigned int mhz = pvr_sunxi_mhz;
		const char *kaynak = "clk_600";
		int uv = 800000;
		struct clk *src;

		if (mhz >= 1008) { mhz = 1008; kaynak = "clk_parent"; uv = 960000; }
		else if (mhz >= 800) { mhz = 800; kaynak = "clk_800"; uv = 840000; }
		else if (mhz >= 600) { mhz = 600; }
		else { mhz = 400; kaynak = "clk_400"; }

		if (!IS_ERR(reg) && regulator_set_voltage(reg, uv, INT_MAX))
			dev_warn(dev, "sunxi: failed to set %d uV\n", uv);
		udelay(200);
		src = devm_clk_get(dev, kaynak);
		if (IS_ERR(src) || clk_set_parent(core, src))
			dev_warn(dev, "sunxi: clk_set_parent %s failed\n", kaynak);
		if (mhz == 1008 && !IS_ERR(src) && clk_set_rate(src, 1008000000UL))
			dev_warn(dev, "sunxi: pll-gpu 1008 MHz failed\n");
		if (clk_set_rate(core, mhz * 1000000UL))
			dev_warn(dev, "sunxi: clk_set_rate %u MHz failed\n", mhz);
		dev_info(dev, "sunxi: core %lu Hz, gpu-supply %d uV\n", clk_get_rate(core),
			 IS_ERR(reg) ? -1 : regulator_get_voltage(reg));
	}
	(void)c600;

	/* vendor sunxi_secure_config */
	sunxi_wr(SUNXI_SMC_GPU_HW_RST, 0x2);
	sunxi_wr(SUNXI_GPU_DRM_CTRL, 0x0);

	udelay(10);
	return 0;
}
