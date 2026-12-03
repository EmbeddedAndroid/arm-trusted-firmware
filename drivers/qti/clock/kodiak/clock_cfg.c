/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Clock configuration data for kodiak (qcs6490).
 */

#include <drivers/qti/clock/clock.h>
#include <drivers/qti/clock/clock_cfg.h>

#define GCC_GPU_CFG_AHB_CBCR		0x00171004U
#define GPU_CC_CX_GMU_CBCR		0x03d91098U
#define GPU_CC_HUB_CX_INT_CBCR		0x03d91204U
#define GPU_CC_TZ_VOTE_GPU_SMMU_CLK	0x03d93000U
#define GPU_CC_TZ_VOTE_GPU_SMMU_GDS	0x03d93004U

static struct clock_group clock_groups[CLOCK_GROUP_TOTAL] = {
	/*
	 * GPU CX for the GPU SMMU setup, voted through its TZ vote: the GPU
	 * config interface, CX, then the GPU SMMU clock vote and the CX GMU
	 * and hub clocks. The TZ vote registers have the CBCR CLK_ENABLE and
	 * CLK_OFF fields. GPU CX takes about 1.7 ms to power up.
	 */
	[CLOCK_GROUP_GPU_SMMU] = {
		.access_clks = (struct clock_desc[]) {
			{ GCC_GPU_CFG_AHB_CBCR },
			{ 0 }
		},
		.pwr_domains = (struct clock_power_domain_desc[]) {
			{ GPU_CC_TZ_VOTE_GPU_SMMU_GDS, .poll_pwr_on = true,
			  .timeout_us = 10000U },
			{ 0 }
		},
		.clks = (struct clock_desc[]) {
			{ GPU_CC_TZ_VOTE_GPU_SMMU_CLK },
			{ GPU_CC_CX_GMU_CBCR },
			{ GPU_CC_HUB_CX_INT_CBCR },
			{ 0 }
		},
	},
};

struct clock_config clock_cfg = {
	.clock_groups = clock_groups,
};
