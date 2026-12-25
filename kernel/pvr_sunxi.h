/* SPDX-License-Identifier: GPL-2.0-only OR MIT */
#ifndef PVR_SUNXI_H
#define PVR_SUNXI_H
#include <linux/device.h>
bool pvr_sunxi_match(struct device *dev);
int pvr_sunxi_power_on(struct device *dev);
#endif
