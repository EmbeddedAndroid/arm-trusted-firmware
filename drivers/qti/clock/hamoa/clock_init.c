/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * TF-A clock driver back-end for hamoa (X1E80100): the secure GPU GDSC
 * controls, GPU CX for the GPU SMMU setup, and the LPASS LPI AON MPU group
 * the ADSP needs.
 */

#include <stdint.h>

#include <common/debug.h>
#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/clock/clock.h>
#include <drivers/qti/clock/clock_driver.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <qti_xpu4.h>

#define GPU_CC_TZ_GDSC_CTRL_GPU_GX		0x03d94000U
#define GPU_CC_TZ_GDSC_CTRL_GPU_CX		0x03d94004U
#define GPU_CC_CX_GMU_CBCR			0x03d9913cU

#define CBCR_FORCE_MEM_PERIPH_ON		BIT_32(13)

/* LPASS LPI AON master port MPU, on the LPASS path to DDR */
#define LPASS_LPIAON_MPU_BASE			0x07e30000U
#define LPIAON_MPU_LLCC_LPI_RG			1U

/* LLCC LPI region (llcc-lpi@ff800000 in the X1E80100 DT), end exclusive */
#define LLCC_LPI_BASE				0xff800000ULL
#define LLCC_LPI_END				0xffe00000ULL

/*
 * Open the LLCC LPI region to the LPASS Q6 and the apps non-secure domain at
 * the LPI AON MPU, which denies client accesses outside its enabled
 * resource groups.
 */
static void lpass_lpiaon_mpu_init(void)
{
	const uintptr_t b = LPASS_LPIAON_MPU_BASE;
	const unsigned int rg = LPIAON_MPU_LLCC_LPI_RG;
	const uint32_t qads = XPU4_QAD_APPS | XPU4_QAD_NS | XPU4_QAD_LPASS_Q6;

	/* XBL leaves the group unused; never take one over. */
	if ((mmio_read_32(b + XPU4_RGCR1(rg)) & XPU4_RGCR1_RGE) != 0U) {
		WARN("LPASS: LPI AON MPU RG%u in use, LLCC LPI left closed\n",
		     rg);
		return;
	}

	qti_xpu4_rg_open(b, rg, LLCC_LPI_BASE, LLCC_LPI_END, qads);
}

int clock_init_image(struct clock_drv_ctxt *drv_ctxt)
{
	int ret;

	(void)drv_ctxt;

	lpass_lpiaon_mpu_init();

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
