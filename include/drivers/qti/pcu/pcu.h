/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_PCU_H
#define QTI_PCU_H

#include <stddef.h>
#include <stdint.h>

#include <lib/utils_def.h>

/*
 * Sequencer memory, in commands: APSS sequencers take 8-bit commands four to
 * a word and start at a 9-bit command address, the apps RSC takes 16-bit
 * commands two to a word.
 */
#define QTI_PCU_SEQ_MEM_CMDS		584U
#define QTI_PCU_SEQ_START_MAX		0x1ffU
#define QTI_PCU_RSC_SEQ_MEM_CMDS	256U
#define QTI_PCU_SEQ_CMDS(seq)		round_up(ARRAY_SIZE(seq), 4U)
#define QTI_PCU_RSC_SEQ_CMDS(seq)	round_up(ARRAY_SIZE(seq), 2U)

/* APSS sequencers with a power-down sequence of their own. */
enum qti_pcu_seq_id {
	QTI_PCU_SEQ_CPU,
	QTI_PCU_SEQ_L3,
	QTI_PCU_SEQ_PLL,
	QTI_PCU_SEQ_PARENT,
	QTI_PCU_SEQ_COUNT,
};

/* Apps RSC modes, in the order of their sequences. */
enum qti_pcu_rsc_mode {
	QTI_PCU_RSC_IDLE,
	QTI_PCU_RSC_SLEEP,
	QTI_PCU_RSC_MODE_COUNT,
};

struct qti_pcu_seq {
	const uint8_t *cmds;
	size_t len;
};

struct qti_pcu_rsc_seq {
	const uint16_t *cmds;
	size_t len;
};

struct qti_pcu_cfg {
	struct qti_pcu_seq seq[QTI_PCU_SEQ_COUNT];
	struct qti_pcu_rsc_seq rsc[QTI_PCU_RSC_MODE_COUNT];
	const uint32_t *pll_seq_ctl;
	size_t pll_seq_ctl_count;
	const uint32_t *saw4_srm_pmic_data;
	size_t saw4_srm_pmic_data_count;
};

extern const struct qti_pcu_cfg qti_pcu_cfg;

void qti_pcu_init(void);
void qti_pcu_cpu_lpm(unsigned int core, unsigned int state);
void qti_pcu_cluster_lpm(unsigned int cluster, unsigned int state);
void qti_pcu_rsc_lpm(enum qti_pcu_rsc_mode mode);

#endif /* QTI_PCU_H */
