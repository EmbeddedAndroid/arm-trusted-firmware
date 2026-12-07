/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <drivers/qti/pcu/apss_regs.h>
#include <drivers/qti/pcu/pcu.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <platform_def.h>

#define PLL_SEQ_START_ADDR(ctl)		((ctl) + 0x4U)

#define SAW4_SRM_CTL_EN			0x3U
#define SAW4_CFG_CLK_DIV_MASK		0x1fU
#define SAW4_CFG_CLK_DIV		0x14U

static uint32_t seq_start[QTI_PCU_SEQ_COUNT];
static uint32_t l3_seq_ctl_run[PLAT_CLUSTER_COUNT];

/* Load a sequence at command @at, word aligned. */
static void load_seq(uint32_t at, const struct qti_pcu_seq *seq)
{
	for (size_t i = 0U; i < seq->len; i += 4U) {
		uint32_t word = 0U;

		for (size_t b = 0U; (b < 4U) && ((i + b) < seq->len); b++) {
			word |= (uint32_t)seq->cmds[i + b] << (b * 8U);
		}
		mmio_write_32(APSS_SEQ_MEM((at + i) / 4U), word);
	}
}

/*
 * Load the sequences back to back from the chipset's first command and set up
 * the parent and PLL sequencers and the cluster SAW4s where the chipset has
 * them.
 */
void qti_pcu_init(void)
{
	const struct qti_pcu_cfg *cfg = &qti_pcu_cfg;
	uint32_t at = cfg->first_cmd;

	for (unsigned int i = 0U; i < QTI_PCU_SEQ_COUNT; i++) {
		seq_start[i] = at;
		load_seq(at, &cfg->seq[i]);
		at += round_up(cfg->seq[i].len, 4U);
	}

	if (qti_pcu_has_seq(QTI_PCU_SEQ_PARENT)) {
		mmio_write_32(APSS_PARENT_IPM + IPM_SEQ_CTL,
			      SEQ_CTL_START(seq_start[QTI_PCU_SEQ_PARENT]) |
			      SEQ_CTL_EN);
	}

	for (size_t i = 0U; i < cfg->pll_seq_ctl_count; i++) {
		mmio_write_32(cfg->pll_seq_ctl[i], SEQ_CTL_EN);
		mmio_write_32(PLL_SEQ_START_ADDR(cfg->pll_seq_ctl[i]),
			      seq_start[QTI_PCU_SEQ_PLL]);
	}

	for (unsigned int cl = 0U; cl < PLAT_CLUSTER_COUNT; cl++) {
		if (cfg->saw4_srm_pmic_data_count != 0U) {
			mmio_write_32(APSS_SAW4(cl) + SAW4_SRM_CTL,
				      SAW4_SRM_CTL_EN);
			mmio_clrsetbits_32(APSS_SAW4(cl) + SAW4_CFG,
					   SAW4_CFG_CLK_DIV_MASK,
					   SAW4_CFG_CLK_DIV);
		}
		for (size_t n = 0U; n < cfg->saw4_srm_pmic_data_count; n++) {
			mmio_write_32(APSS_SAW4(cl) + SAW4_SRM_PMIC_DATA(n),
				      cfg->saw4_srm_pmic_data[n]);
		}
		l3_seq_ctl_run[cl] = mmio_read_32(APSS_CL_IPM(cl) +
						  IPM_SEQ_CTL);
	}
}

bool qti_pcu_has_seq(enum qti_pcu_seq_id id)
{
	assert(id < QTI_PCU_SEQ_COUNT);

	return qti_pcu_cfg.seq[id].len != 0U;
}

/* Have the core sequencer power the core down on its next request. */
void qti_pcu_cpu_arm(unsigned int core, unsigned int pwr_idx)
{
	assert(core < PLATFORM_CORE_COUNT);

	mmio_write_32(APSS_CPU_IPM(core) + IPM_SEQ_CTL,
		      SEQ_CTL_START(seq_start[QTI_PCU_SEQ_CPU]) |
		      SEQ_CTL_PWR_IDX(pwr_idx) | SEQ_CTL_EN);
}

void qti_pcu_cpu_disarm(unsigned int core)
{
	assert(core < PLATFORM_CORE_COUNT);

	mmio_write_32(APSS_CPU_IPM(core) + IPM_SEQ_CTL, CPU_SEQ_CTL_RESET);
}

/* As qti_pcu_cpu_arm(), for the L3 of a cluster, if it has a sequence. */
void qti_pcu_cluster_arm(unsigned int cluster, unsigned int pwr_idx)
{
	assert(cluster < PLAT_CLUSTER_COUNT);

	if (!qti_pcu_has_seq(QTI_PCU_SEQ_L3)) {
		return;
	}

	mmio_write_32(APSS_CL_IPM(cluster) + IPM_SEQ_CTL,
		      SEQ_CTL_START(seq_start[QTI_PCU_SEQ_L3]) |
		      SEQ_CTL_PWR_IDX(pwr_idx) | SEQ_CTL_EN);
}

void qti_pcu_cluster_disarm(unsigned int cluster)
{
	assert(cluster < PLAT_CLUSTER_COUNT);

	if (!qti_pcu_has_seq(QTI_PCU_SEQ_L3)) {
		return;
	}

	mmio_write_32(APSS_CL_IPM(cluster) + IPM_SEQ_CTL,
		      l3_seq_ctl_run[cluster]);
}
