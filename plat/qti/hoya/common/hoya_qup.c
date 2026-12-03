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

#include <hoya_qup.h>
#include <vmidmt_hal.h>

#define CBCR_CLK_OFF				BIT_32(31)

/* QUPv3 wrapper VMIDMTs: 48 stream match entries, 6-bit internal SIDs */
#define QUPV3_VMIDMT_ENTRIES			48U

/* No VMID may access the VMIDMT configuration but through the secure world */
static struct hal_vmidmt_access_config acc_ctl = { { 0xFFFFFFFFU }, { 0U } };

static int qup_vmidmt_init(uintptr_t base, const struct hoya_qup_sid *map,
			   size_t count)
{
	struct hal_vmidmt_info info = {
		.base_addr = base,
		.dev_params = { .entry_count = QUPV3_VMIDMT_ENTRIES },
	};
	struct hal_vmidmt_default_vmid_config bypass = {
		.p_access_control = &acc_ctl,
		.bypass_vmid = 0U,
	};
	struct hal_vmidmt_default_secure_vmid_config sec = {
		.p_default_secure_config = &bypass,
		.secure_extensions = HAL_VMIDMT_SECURE_EXT_DEFAULT,
	};
	struct hal_vmidmt_bus_attrib attr = { 0 };
	struct hal_vmidmt_context_config ctx = { .p_bus_attrib = &attr };

	if (vmidmt_hal_init(&info, &sec, NULL, NULL) != HAL_VMIDMT_NO_ERROR) {
		return -1;
	}

	for (size_t i = 0U; i < count; i++) {
		ctx.u_vmid = map[i].vmid;
		if (vmidmt_hal_config_ctx(&info, map[i].sid, &ctx) !=
		    HAL_VMIDMT_NO_ERROR) {
			return -1;
		}
	}

	/* Unmatched streams keep bypassing with VMID 0, as before. */
	if ((vmidmt_hal_enable_client(&info, true) != HAL_VMIDMT_NO_ERROR) ||
	    (vmidmt_hal_enable_client(&info, false) != HAL_VMIDMT_NO_ERROR)) {
		return -1;
	}

	return 0;
}

static bool vote_on(uintptr_t vote, uint32_t bit, uintptr_t cbcr)
{
	bool was_on = (mmio_read_32(vote) & bit) != 0U;

	mmio_setbits_32(vote, bit);
	for (unsigned int n = 0U; n < 500U; n++) {
		if ((mmio_read_32(cbcr) & CBCR_CLK_OFF) == 0U) {
			break;
		}
		udelay(1U);
	}

	return was_on;
}

/*
 * Give the QUPv3 resources Linux drives (the serial engines and GPI
 * channels the boot firmware assigns to HLOS) the HLOS VMIDs in the QUPv3
 * wrapper VMIDMTs, so their DMA reaches the APPS SMMU on the HLOS streams.
 * The wrapper AHB clock is voted on for the setup and the vote restored.
 */
void hoya_qup_init(void)
{
	for (size_t i = 0U; i < hoya_qup_wrapper_count; i++) {
		const struct hoya_qup_wrapper *w = &hoya_qup_wrappers[i];
		bool was_on = vote_on(w->vote, w->vote_bit, w->cbcr);

		if (qup_vmidmt_init(w->vmidmt, w->map, w->count) != 0) {
			ERROR("QUP: VMIDMT 0x%lx setup failed\n", w->vmidmt);
		}

		if (!was_on) {
			mmio_clrbits_32(w->vote, w->vote_bit);
		}
	}
}
