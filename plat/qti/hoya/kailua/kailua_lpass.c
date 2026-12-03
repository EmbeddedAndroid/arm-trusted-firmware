/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>
#include <stdint.h>

#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <kailua_setup.h>
#include <qti_plat.h>

#define GCC_LPASS_CFG_NOC_SWAY_CBCR		0x00147000U
#define LPASS_AON_CC_PDC_HM_RETENTION_VOTE	0x06e1f004U
#define LPASS_AON_CC_AUDIO_HM_RETENTION_VOTE	0x06e1f008U

#define CBCR_CLK_ENABLE				BIT_32(0)
#define CBCR_CLK_OFF				BIT_32(31)
#define SECURE_RETENTION_VOTE			BIT_32(0)
#define SECURE_GDSC_HW_CONTROL_OVERRIDE		BIT_32(1)

#define POLL_RETRIES				500U

/*
 * Keep the LPASS audio and PDC hardware module power domains under their
 * voting logic, which an override would bypass, and vote for their
 * register retention, so that the LPASS SMMU state survives their power
 * collapse.
 */
static void lpass_retention_vote(void)
{
	static const uintptr_t votes[] = {
		LPASS_AON_CC_AUDIO_HM_RETENTION_VOTE,
		LPASS_AON_CC_PDC_HM_RETENTION_VOTE,
	};
	bool sway_on = (mmio_read_32(GCC_LPASS_CFG_NOC_SWAY_CBCR) &
			CBCR_CLK_ENABLE) != 0U;
	unsigned int i;

	mmio_setbits_32(GCC_LPASS_CFG_NOC_SWAY_CBCR, CBCR_CLK_ENABLE);
	for (i = 0U; i < POLL_RETRIES; i++) {
		if ((mmio_read_32(GCC_LPASS_CFG_NOC_SWAY_CBCR) &
		     CBCR_CLK_OFF) == 0U) {
			break;
		}
		udelay(1U);
	}
	if (i == POLL_RETRIES) {
		WARN("LPASS: config NoC clock did not turn on\n");
	} else {
		for (i = 0U; i < ARRAY_SIZE(votes); i++) {
			mmio_clrsetbits_32(votes[i],
					   SECURE_GDSC_HW_CONTROL_OVERRIDE,
					   SECURE_RETENTION_VOTE);
		}
	}

	if (!sway_on) {
		mmio_clrbits_32(GCC_LPASS_CFG_NOC_SWAY_CBCR, CBCR_CLK_ENABLE);
	}
}

/*
 * Secure LPASS setup for the ADSP, done once at cold boot.
 */
void kailua_lpass_init(void)
{
	lpass_retention_vote();
}
