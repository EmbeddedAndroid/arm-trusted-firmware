/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * TF-A clock driver back-end for talos: GPU CX for the GPU SMMU setup.
 */

#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/clock/clock.h>
#include <drivers/qti/clock/clock_driver.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

/* The CX register retention control of Talos is in the CX GDSCR. */
#define GPU_CC_CX_GDSCR			0x0509106cU
#define GDSCR_RETAIN_FF_ENABLE		BIT_32(11)

int clock_init_image(struct clock_drv_ctxt *drv_ctxt)
{
	int ret;

	(void)drv_ctxt;

	if (chipinfo_is_part_disabled(CHIPINFO_PART_GPU, 0U)) {
		return 0;
	}

	ret = clock_group_enable(CLOCK_GROUP_GPU_SMMU);
	if (ret != 0) {
		return ret;
	}
	mmio_setbits_32(GPU_CC_CX_GDSCR, GDSCR_RETAIN_FF_ENABLE);

	return 0;
}

int clock_post_init_image(struct clock_drv_ctxt *drv_ctxt)
{
	(void)drv_ctxt;

	clock_group_disable(CLOCK_GROUP_GPU_SMMU);

	return 0;
}
