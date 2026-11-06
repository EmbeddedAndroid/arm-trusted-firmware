/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * TF-A clock driver back-end for pakala (SM8750): GPU CX for the GPU
 * registers BL31 programs at cold boot.
 */

#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/clock/clock.h>
#include <drivers/qti/clock/clock_driver.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#define GPU_CC_TZ_GDSC_CTRL_GPU_CX	0x03d94004U

/* Adreno 830 CX_MISC (cx_mem at 0x03d9e000) software feature fuses */
#define GPU_CX_MISC_SW_FUSE_VALUE	0x03d9f000U
#define SW_FUSE_FASTBLEND		BIT_32(0)
#define SW_FUSE_LPAC			BIT_32(1)
#define SW_FUSE_RAYTRACING		BIT_32(2)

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

	/*
	 * CX register retention keeps what BL31 writes in the clock window
	 * over the CX collapses that follow. Only the secure world may write
	 * the software feature fuses; Linux reads them back on the first GMU
	 * start.
	 */
	clock_hal_gdsc_retain(GPU_CC_TZ_GDSC_CTRL_GPU_CX);
	mmio_write_32(GPU_CX_MISC_SW_FUSE_VALUE,
		      SW_FUSE_FASTBLEND | SW_FUSE_LPAC | SW_FUSE_RAYTRACING);

	return 0;
}

int clock_post_init_image(struct clock_drv_ctxt *drv_ctxt)
{
	(void)drv_ctxt;

	clock_group_disable(CLOCK_GROUP_GPU_SMMU);

	return 0;
}
