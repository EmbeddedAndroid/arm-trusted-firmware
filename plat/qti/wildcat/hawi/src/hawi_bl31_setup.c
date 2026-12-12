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

#include <qti_plat.h>

/*
 * QUPv3 wrapper VMIDMT: maps the internal stream id of each master of the
 * wrapper (GPII n: n, serial engine n: 0x10 + n, GSI of GPII n: 0x20 + n)
 * to the VMID the wrapper puts into the low bits of its APPS SMMU stream.
 */
#define QUP_VMIDMT_SCR0			0x0U
#define QUP_VMIDMT_NSCR0		0x400U
#define QUP_VMIDMT_CR0_CLIENTPD		BIT_32(0)
#define QUP_VMIDMT_CR0_USFCFG		BIT_32(10)
#define QUP_VMIDMT_SIDR0		0x20U
#define QUP_VMIDMT_SIDR0_NUMSMRG	GENMASK_32(7, 0)
#define QUP_VMIDMT_SMR(n)		(0x800U + 4U * (n))
#define QUP_VMIDMT_S2VR(n)		(0xc00U + 4U * (n))
#define QUP_VMIDMT_SMR_VALID		BIT_32(31)
#define QUP_VMIDMT_SMR_ID_MASK		0x3fU
/* Non-secure (NSCFG 3), bypass (TYPE 1), VMID in bits 4:0 */
#define QUP_VMIDMT_S2VR_NS_BYPASS	0x000d0000U
#define QUP_SID_GPII(n)			(n)
#define QUP_SID_SE(n)			(0x10U + (n))
#define QUP_SID_GSI(n)			(0x20U + (n))
#define QUP_VMID_HLOS			3U
#define QUP_VMID_HLOS_GSI		0x16U

#define GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_1	0x00153044U
#define GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_2	0x0015304cU
#define GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_3	0x00153054U
#define CBCR_CLK_OFF				BIT_32(31)

struct hawi_qup {
	uintptr_t vmidmt;
	uintptr_t ahb_vote;
	uint32_t ahb_vote_bit;
	uintptr_t ahb_cbcr;
	uint32_t se_mask;
	uint32_t gpii_count;
};

/*
 * The serial engines and GPI channels the device tree describes for Linux.
 * QUPv3 1 SE7, the debug UART, stays out: it runs in FIFO mode without DMA,
 * and on SM8650 mapping the debug UART breaks Linux s2idle.
 */
static const struct hawi_qup hawi_qups[] = {
	{	/* QUPv3 1: SE0-6, GPII 0-6 */
		.vmidmt = 0x00ac6000U,
		.ahb_vote = GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_1,
		.ahb_vote_bit = BIT_32(21),
		.ahb_cbcr = 0x00123144U,
		.se_mask = 0x7fU,
		.gpii_count = 7U,
	},
	{	/* QUPv3 2: SE0-4, GPII 0-4 */
		.vmidmt = 0x008c6000U,
		.ahb_vote = GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_2,
		.ahb_vote_bit = BIT_32(1),
		.ahb_cbcr = 0x0012329cU,
		.se_mask = 0x1fU,
		.gpii_count = 5U,
	},
	{	/* QUPv3 3: SE0-5, GPII 0-4 */
		.vmidmt = 0x019c6000U,
		.ahb_vote = GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_3,
		.ahb_vote_bit = BIT_32(9),
		.ahb_cbcr = 0x001233f4U,
		.se_mask = 0x3fU,
		.gpii_count = 5U,
	},
	{	/* QUPv3 4: SE0-4, GPII 0-4 */
		.vmidmt = 0x01ac6000U,
		.ahb_vote = GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_3,
		.ahb_vote_bit = BIT_32(23),
		.ahb_cbcr = 0x0012354cU,
		.se_mask = 0x1fU,
		.gpii_count = 5U,
	},
};

static bool qup_vmidmt_matched(uintptr_t base, uint32_t num, uint32_t id)
{
	uint32_t n, smr, mask;

	for (n = 0U; n < num; n++) {
		smr = mmio_read_32(base + QUP_VMIDMT_SMR(n));
		mask = ~(smr >> 16) & QUP_VMIDMT_SMR_ID_MASK;
		if (((smr & QUP_VMIDMT_SMR_VALID) != 0U) &&
		    (((smr ^ id) & mask) == 0U)) {
			return true;
		}
	}

	return false;
}

/* An id matched twice takes the bypass VMID again, so map it only once. */
static void qup_vmidmt_map(uintptr_t base, uint32_t *next, uint32_t num,
			   uint32_t id, uint32_t vmid)
{
	if (qup_vmidmt_matched(base, num, id)) {
		return;
	}

	while ((*next < num) &&
	       ((mmio_read_32(base + QUP_VMIDMT_SMR(*next)) &
		 QUP_VMIDMT_SMR_VALID) != 0U)) {
		(*next)++;
	}

	if (*next == num) {
		ERROR("QUP VMIDMT 0x%lx: no free stream match group\n", base);
		panic();
	}

	mmio_write_32(base + QUP_VMIDMT_S2VR(*next),
		      QUP_VMIDMT_S2VR_NS_BYPASS | vmid);
	mmio_write_32(base + QUP_VMIDMT_SMR(*next), QUP_VMIDMT_SMR_VALID | id);
}

/*
 * A VMIDMT the boot firmware left disabled passes every stream with the
 * bypass VMID. Enable it with unmatched streams still bypassing, so that
 * only the streams mapped here change.
 */
static void qup_vmidmt_enable(uintptr_t base)
{
	uint32_t bits = QUP_VMIDMT_CR0_CLIENTPD | QUP_VMIDMT_CR0_USFCFG;

	if ((mmio_read_32(base + QUP_VMIDMT_SCR0) &
	     QUP_VMIDMT_CR0_CLIENTPD) == 0U) {
		return;
	}

	mmio_clrbits_32(base + QUP_VMIDMT_NSCR0, bits);
	mmio_clrbits_32(base + QUP_VMIDMT_SCR0, bits);
}

static bool qup_ahb_vote_on(const struct hawi_qup *q)
{
	bool was_on = (mmio_read_32(q->ahb_vote) & q->ahb_vote_bit) != 0U;
	unsigned int n;

	mmio_setbits_32(q->ahb_vote, q->ahb_vote_bit);
	for (n = 0U; n < 500U; n++) {
		if ((mmio_read_32(q->ahb_cbcr) & CBCR_CLK_OFF) == 0U) {
			break;
		}
		udelay(1U);
	}

	return was_on;
}

/*
 * The boot firmware leaves the streams of the QUPv3 masters Linux drives
 * unmatched, or the whole VMIDMT disabled, so their DMA faults in the
 * VMIDMT or leaves with the bypass VMID 0, a stream the APPS SMMU has no
 * mapping for. Map them to the HLOS VMIDs in the free stream match groups,
 * leaving any id the boot firmware already matches alone.
 */
static void hawi_qup_init(void)
{
	unsigned int i;
	uint32_t n;

	for (i = 0U; i < ARRAY_SIZE(hawi_qups); i++) {
		const struct hawi_qup *q = &hawi_qups[i];
		bool was_on = qup_ahb_vote_on(q);
		uint32_t num = mmio_read_32(q->vmidmt + QUP_VMIDMT_SIDR0) &
			       QUP_VMIDMT_SIDR0_NUMSMRG;
		uint32_t next = 0U;

		for (n = 0U; n < 8U; n++) {
			if ((q->se_mask & BIT_32(n)) != 0U) {
				qup_vmidmt_map(q->vmidmt, &next, num,
					       QUP_SID_SE(n), QUP_VMID_HLOS);
			}
		}

		for (n = 0U; n < q->gpii_count; n++) {
			qup_vmidmt_map(q->vmidmt, &next, num, QUP_SID_GPII(n),
				       QUP_VMID_HLOS);
			qup_vmidmt_map(q->vmidmt, &next, num, QUP_SID_GSI(n),
				       QUP_VMID_HLOS_GSI);
		}

		qup_vmidmt_enable(q->vmidmt);

		if (!was_on) {
			mmio_clrbits_32(q->ahb_vote, q->ahb_vote_bit);
		}
	}
}

void plat_qti_bl31_setup_post(void)
{
	plat_qti_lpass_init();
	hawi_qup_init();
}
