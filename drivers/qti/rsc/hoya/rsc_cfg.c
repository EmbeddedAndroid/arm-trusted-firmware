/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <drivers/qti/rsc/rsc.h>
#include <lib/cassert.h>
#include <lib/utils_def.h>

#include <rsc_seq_regs.h>

static const uint16_t idle_seq[] = {
	0x7000, 0x1000,
};

static const uint16_t ss_sleep_seq[] = {
	0x0006, 0x501f, 0x0002, 0x701b, 0x0006, 0x0006, 0x0005, 0x0005,
	0x0005, 0x5008, 0x7008, 0x500c, 0x700c, 0x5010, 0x7010, 0x5011,
	0x7011, 0x5012, 0x7012, 0x5017, 0x7017, 0x501d, 0x501e, 0x7000,
	0x401d, 0x401e, 0x5009, 0x7009, 0x500d, 0x700d, 0x5013, 0x7013,
	0x5014, 0x7014, 0x5015, 0x7015, 0x5018, 0x7018, 0x401f, 0x601b,
	0x1000,
};

const struct qti_rsc_cfg qti_rsc_cfg = {
	.seq = {
		[QTI_RSC_MODE_IDLE] = {
			.cmds = idle_seq,
			.len = ARRAY_SIZE(idle_seq),
		},
		[QTI_RSC_MODE_SS_SLEEP] = {
			.cmds = ss_sleep_seq,
			.len = ARRAY_SIZE(ss_sleep_seq),
		},
	},
};

CASSERT(QTI_RSC_SEQ_CMDS(idle_seq) + QTI_RSC_SEQ_CMDS(ss_sleep_seq) <=
	RSC_SEQ_MEM_CMDS, assert_qti_rsc_seq_mem_size);
