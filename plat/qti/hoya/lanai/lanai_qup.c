/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stddef.h>
#include <stdint.h>

#include <lib/utils_def.h>

#include <hoya_qup.h>

/* TZ votes for the QUPv3 wrapper 1 and 2 clocks */
#define GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_1	0x00153040U
#define GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_2	0x00153048U
#define VOTE_1_QUPV3_WRAP_1_S_AHB		BIT_32(21)
#define VOTE_2_QUPV3_WRAP_2_S_AHB		BIT_32(1)
#define GCC_QUPV3_WRAP_1_S_AHB_CBCR		0x00123140U
#define GCC_QUPV3_WRAP_2_S_AHB_CBCR		0x00123290U

#define QUPV3_1_VMIDMT_BASE			0x00ac6000U
#define QUPV3_2_VMIDMT_BASE			0x008c6000U

/*
 * The APPS SMMU stream of a QUPv3 2 transaction is 0x420 + its VMID, so an
 * SE left unmapped masters as 0x420 instead of the HLOS SE stream 0x423, and
 * an HLOS GPII as 0x420 instead of 0x436.
 */

/* HLOS GPIIs 0-3 and serial engines 0, 2, 3, 4, 6 and 7 */
static const struct hoya_qup_sid qupv3_1_hlos[] = {
	HOYA_QUP_GPII(0), HOYA_QUP_GPII(1), HOYA_QUP_GPII(2), HOYA_QUP_GPII(3),
	HOYA_QUP_SE(0), HOYA_QUP_SE(2), HOYA_QUP_SE(3), HOYA_QUP_SE(4),
	HOYA_QUP_SE(6), HOYA_QUP_SE(7), HOYA_QUP_GSI(0), HOYA_QUP_GSI(1),
	HOYA_QUP_GSI(2), HOYA_QUP_GSI(3),
};

/*
 * HLOS GPIIs 0-4 and serial engines 0-3, 5 and 6. SE7, the debug UART,
 * runs in FIFO mode without DMA, and mapping it breaks Linux s2idle: the
 * engine keeps its interrupt asserted after its port is suspended.
 */
static const struct hoya_qup_sid qupv3_2_hlos[] = {
	HOYA_QUP_GPII(0), HOYA_QUP_GPII(1), HOYA_QUP_GPII(2), HOYA_QUP_GPII(3),
	HOYA_QUP_GPII(4), HOYA_QUP_SE(0), HOYA_QUP_SE(1), HOYA_QUP_SE(2),
	HOYA_QUP_SE(3), HOYA_QUP_SE(5), HOYA_QUP_SE(6), HOYA_QUP_GSI(0),
	HOYA_QUP_GSI(1), HOYA_QUP_GSI(2), HOYA_QUP_GSI(3), HOYA_QUP_GSI(4),
};

const struct hoya_qup_wrapper hoya_qup_wrappers[] = {
	{
		.vmidmt = QUPV3_1_VMIDMT_BASE,
		.vote = GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_1,
		.vote_bit = VOTE_1_QUPV3_WRAP_1_S_AHB,
		.cbcr = GCC_QUPV3_WRAP_1_S_AHB_CBCR,
		.map = qupv3_1_hlos,
		.count = ARRAY_SIZE(qupv3_1_hlos),
	},
	{
		.vmidmt = QUPV3_2_VMIDMT_BASE,
		.vote = GCC_APCS_TZ_CLOCK_BRANCH_ENA_VOTE_2,
		.vote_bit = VOTE_2_QUPV3_WRAP_2_S_AHB,
		.cbcr = GCC_QUPV3_WRAP_2_S_AHB_CBCR,
		.map = qupv3_2_hlos,
		.count = ARRAY_SIZE(qupv3_2_hlos),
	},
};

const size_t hoya_qup_wrapper_count = ARRAY_SIZE(hoya_qup_wrappers);
