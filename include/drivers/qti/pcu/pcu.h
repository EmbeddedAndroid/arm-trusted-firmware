/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_PCU_H
#define QTI_PCU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <lib/utils_def.h>

/*
 * Sequencer memory, in 8-bit commands, and the last command a sequence can
 * start at (a 9-bit start address).
 */
#define QTI_PCU_SEQ_MEM_CMDS		584U
#define QTI_PCU_SEQ_START_MAX		0x1ffU
#define QTI_PCU_SEQ_CMDS(seq)		round_up(ARRAY_SIZE(seq), 4U)

/* Power indices the core and L3 sequences branch on. */
#define QTI_PCU_PWR_IDX_OFF		3U
#define QTI_PCU_PWR_IDX_DEEPOFF		4U

/* APSS sequencers with a power-down sequence of their own. */
enum qti_pcu_seq_id {
	QTI_PCU_SEQ_CPU,
	QTI_PCU_SEQ_L3,
	QTI_PCU_SEQ_PLL,
	QTI_PCU_SEQ_PARENT,
	QTI_PCU_SEQ_COUNT,
};

/* A sequencer without commands is left alone. */
struct qti_pcu_seq {
	const uint8_t *cmds;
	size_t len;
};

struct qti_pcu_cfg {
	uint32_t first_cmd;
	struct qti_pcu_seq seq[QTI_PCU_SEQ_COUNT];
	const uint32_t *pll_seq_ctl;
	size_t pll_seq_ctl_count;
	const uint32_t *saw4_srm_pmic_data;
	size_t saw4_srm_pmic_data_count;
};

extern const struct qti_pcu_cfg qti_pcu_cfg;

void qti_pcu_init(void);
bool qti_pcu_has_seq(enum qti_pcu_seq_id id);
void qti_pcu_cpu_arm(unsigned int core, unsigned int pwr_idx);
void qti_pcu_cpu_disarm(unsigned int core);
void qti_pcu_cluster_arm(unsigned int cluster, unsigned int pwr_idx);
void qti_pcu_cluster_disarm(unsigned int cluster);

#endif /* QTI_PCU_H */
