/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <stdint.h>

#include <drivers/qti/pcu/pcu.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <platform_def.h>

#define APSS_CPU_IPM(core)		(QTI_APSS_HM_BASE + 0x800000U + \
					 ((core) * 0x10000U))
#define APSS_CL_IPM(cl)			(QTI_APSS_HM_BASE + 0x880000U + \
					 ((cl) * 0x10000U))
#define APSS_PARENT_IPM			(QTI_APSS_HM_BASE + 0x8a0000U)
#define APSS_SEQ_MEM(n)			(QTI_APSS_HM_BASE + 0x8c0000U + \
					 ((n) * 4U))
#define APSS_SAW4_SRM(cl)		(QTI_APSS_HM_BASE + 0x900000U + \
					 ((cl) * 0x1000U))
#define APPS_RSC			(QTI_APSS_HM_BASE + 0xa00000U)

#define SEQ_CTL				0x24U
#define SEQ_CTL_EN			BIT_32(0)
#define SEQ_CTL_PWR_IDX(idx)		((uint32_t)(idx) << 8)
#define SEQ_CTL_START(addr)		((uint32_t)(addr) << 16)
#define CPU_SEQ_CTL_RESET		0x400U
#define PLL_SEQ_START_ADDR(ctl)		((ctl) + 0x4U)

#define SAW4_SRM_CTL			0x0U
#define SAW4_CFG			0xcU
#define SAW4_SRM_PMIC_DATA(n)		(0x40U + ((n) * 4U))
#define SAW4_SRM_CTL_EN			0x3U
#define SAW4_CFG_CLK_DIV_MASK		0x1fU
#define SAW4_CFG_CLK_DIV		0x14U

/* RSC sequencer memory, two 16-bit commands per word, byte addressed. */
#define RSC_HIDDEN_TCS_CTRL		(APPS_RSC + 0x1cU)
#define RSC_SEQ_OVERRIDE_START_ADDR	(APPS_RSC + 0x400U)
#define RSC_SEQ_MEM(n)			(APPS_RSC + 0x600U + ((n) * 4U))
#define RSC_HIDDEN_TCS_OWNER_MASK	0x3U
#define RSC_HIDDEN_TCS_OWNER_HLOS	0x2U
#define RSC_SEQ_OVERRIDE_VALID		BIT_32(31)

static uint32_t seq_start[QTI_PCU_SEQ_COUNT];
static uint32_t rsc_start[QTI_PCU_RSC_MODE_COUNT];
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

static void load_rsc_seq(uint32_t at, const struct qti_pcu_rsc_seq *seq)
{
	for (size_t i = 0U; i < seq->len; i += 2U) {
		uint32_t word = seq->cmds[i];

		if ((i + 1U) < seq->len) {
			word |= (uint32_t)seq->cmds[i + 1U] << 16;
		}
		mmio_write_32(RSC_SEQ_MEM((at + i) / 2U), word);
	}
}

/* Sequences go back to back from command 0 of each sequencer memory. */
static void layout(const struct qti_pcu_cfg *cfg)
{
	uint32_t at = 0U;

	for (unsigned int i = 0U; i < QTI_PCU_SEQ_COUNT; i++) {
		seq_start[i] = at;
		at += round_up(cfg->seq[i].len, 4U);
	}

	at = 0U;
	for (unsigned int m = 0U; m < QTI_PCU_RSC_MODE_COUNT; m++) {
		rsc_start[m] = at * 2U;
		at += round_up(cfg->rsc[m].len, 2U);
	}
}

void qti_pcu_init(void)
{
	const struct qti_pcu_cfg *cfg = &qti_pcu_cfg;

	layout(cfg);

	for (unsigned int i = 0U; i < QTI_PCU_SEQ_COUNT; i++) {
		load_seq(seq_start[i], &cfg->seq[i]);
	}

	for (unsigned int m = 0U; m < QTI_PCU_RSC_MODE_COUNT; m++) {
		load_rsc_seq(rsc_start[m] / 2U, &cfg->rsc[m]);
	}
	mmio_clrsetbits_32(RSC_HIDDEN_TCS_CTRL, RSC_HIDDEN_TCS_OWNER_MASK,
			   RSC_HIDDEN_TCS_OWNER_HLOS);
	qti_pcu_rsc_lpm(QTI_PCU_RSC_IDLE);

	mmio_write_32(APSS_PARENT_IPM + SEQ_CTL,
		      SEQ_CTL_START(seq_start[QTI_PCU_SEQ_PARENT]) | SEQ_CTL_EN);

	for (size_t i = 0U; i < cfg->pll_seq_ctl_count; i++) {
		mmio_write_32(cfg->pll_seq_ctl[i], SEQ_CTL_EN);
		mmio_write_32(PLL_SEQ_START_ADDR(cfg->pll_seq_ctl[i]),
			      seq_start[QTI_PCU_SEQ_PLL]);
	}

	for (unsigned int cl = 0U; cl < PLAT_CLUSTER_COUNT; cl++) {
		mmio_write_32(APSS_SAW4_SRM(cl) + SAW4_SRM_CTL, SAW4_SRM_CTL_EN);
		mmio_clrsetbits_32(APSS_SAW4_SRM(cl) + SAW4_CFG,
				   SAW4_CFG_CLK_DIV_MASK, SAW4_CFG_CLK_DIV);
		for (size_t n = 0U; n < cfg->saw4_srm_pmic_data_count; n++) {
			mmio_write_32(APSS_SAW4_SRM(cl) + SAW4_SRM_PMIC_DATA(n),
				      cfg->saw4_srm_pmic_data[n]);
		}
		l3_seq_ctl_run[cl] = mmio_read_32(APSS_CL_IPM(cl) + SEQ_CTL);
	}
}

/*
 * Arm the core sequencer to power the core down to @state on its next
 * power-down request; state 0 disarms it.
 */
void qti_pcu_cpu_lpm(unsigned int core, unsigned int state)
{
	uint32_t val = CPU_SEQ_CTL_RESET;

	assert(core < PLATFORM_CORE_COUNT);

	if (state != 0U) {
		val = SEQ_CTL_START(seq_start[QTI_PCU_SEQ_CPU]) |
		      SEQ_CTL_PWR_IDX(state) | SEQ_CTL_EN;
	}
	mmio_write_32(APSS_CPU_IPM(core) + SEQ_CTL, val);
}

/* As qti_pcu_cpu_lpm(), for the L3 sequencer of a cluster. */
void qti_pcu_cluster_lpm(unsigned int cluster, unsigned int state)
{
	uint32_t val;

	assert(cluster < PLAT_CLUSTER_COUNT);

	val = l3_seq_ctl_run[cluster];
	if (state != 0U) {
		val = SEQ_CTL_START(seq_start[QTI_PCU_SEQ_L3]) |
		      SEQ_CTL_PWR_IDX(state) | SEQ_CTL_EN;
	}
	mmio_write_32(APSS_CL_IPM(cluster) + SEQ_CTL, val);
}

/* Select the sequence the apps RSC runs when the parent sequencer hands off. */
void qti_pcu_rsc_lpm(enum qti_pcu_rsc_mode mode)
{
	assert(mode < QTI_PCU_RSC_MODE_COUNT);

	mmio_write_32(RSC_SEQ_OVERRIDE_START_ADDR,
		      RSC_SEQ_OVERRIDE_VALID | rsc_start[mode]);
}
