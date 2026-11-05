/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * TF-A clock driver back-end for hamoa (X1E80100): the secure GPU GDSC
 * controls, and GPU CX for the GPU SMMU setup.
 */

#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/clock/clock.h>
#include <drivers/qti/clock/clock_driver.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#define GPU_CC_TZ_GDSC_CTRL_GPU_GX		0x03d94000U
#define GPU_CC_TZ_GDSC_CTRL_GPU_CX		0x03d94004U
#define GPU_CC_CX_GMU_CBCR			0x03d9913cU

#define CBCR_FORCE_MEM_PERIPH_ON		BIT_32(13)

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
	 * XBL leaves the secure GPU GDSC controls at reset. Leave the CX and
	 * GX GDSCs to the voting logic with flip-flop retention, so that what
	 * qti_smmu_clocked_init() writes survives the CX collapses that
	 * follow, and keep the CX GMU memories powered, as the GMU expects.
	 */
	clock_hal_gdsc_retain(GPU_CC_TZ_GDSC_CTRL_GPU_CX);
	clock_hal_gdsc_retain(GPU_CC_TZ_GDSC_CTRL_GPU_GX);
	mmio_setbits_32(GPU_CC_CX_GMU_CBCR, CBCR_FORCE_MEM_PERIPH_ON);

	return 0;
}

int clock_post_init_image(struct clock_drv_ctxt *drv_ctxt)
{
	(void)drv_ctxt;

	clock_group_disable(CLOCK_GROUP_GPU_SMMU);

	return 0;
}
