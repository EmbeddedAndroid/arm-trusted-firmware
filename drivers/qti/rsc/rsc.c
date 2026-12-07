/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#include <common/debug.h>
#include <drivers/qti/rsc/rsc.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <platform_def.h>
#include <rsc_seq_regs.h>

#define RSC_PARAM_CONFIG		(QTI_APPS_RSC_BASE + 0x8U)
#define RSC_HIDDEN_TCS_CTRL		(QTI_APPS_RSC_BASE + 0x1cU)
#define RSC_SEQ_OVERRIDE_START_ADDR	(QTI_APPS_RSC_BASE + 0x400U)
#define RSC_SEQ_BUSY			(QTI_APPS_RSC_BASE + 0x404U)
#define RSC_SEQ_BR_ADDR(i)		(QTI_APPS_RSC_BASE + \
					 RSC_SEQ_BR_ADDR_OFF + ((i) * 4U))
#define RSC_SEQ_MEM(n)			(QTI_APPS_RSC_BASE + \
					 RSC_SEQ_MEM_OFF + ((n) * 4U))

#define RSC_PARAM_CONFIG_SEQ_WORDS(v)	(((v) >> 16) & 0xffU)
#define RSC_HIDDEN_TCS_OWNER_MASK	0x3U
#define RSC_HIDDEN_TCS_OWNER_HLOS	0x2U
#define RSC_SEQ_BUSY_STAT		BIT_32(0)
#define RSC_SEQ_OVERRIDE_VALID		BIT_32(31)

/* Sequencer addresses are in bytes, two per 16-bit command. */
static uint32_t seq_start[QTI_RSC_MODE_COUNT];
static bool rsc_ready;

static void load_seq(uint32_t at, const struct qti_rsc_seq *seq)
{
	for (size_t i = 0U; i < seq->len; i += 2U) {
		uint32_t word = seq->cmds[i];

		if ((i + 1U) < seq->len) {
			word |= (uint32_t)seq->cmds[i + 1U] << 16;
		}
		mmio_write_32(RSC_SEQ_MEM((at + i) / 2U), word);
	}
}

/*
 * Load the sequences back to back from command 0, word aligned, give the
 * hidden TCS to HLOS and select the idle mode.
 */
int qti_rsc_init(void)
{
	const struct qti_rsc_cfg *cfg = &qti_rsc_cfg;
	uint32_t words;
	uint32_t at = 0U;

	if ((mmio_read_32(RSC_SEQ_BUSY) & RSC_SEQ_BUSY_STAT) != 0U) {
		ERROR("RSC: sequencer busy\n");
		return -EBUSY;
	}

	words = RSC_PARAM_CONFIG_SEQ_WORDS(mmio_read_32(RSC_PARAM_CONFIG));

	for (unsigned int m = 0U; m < QTI_RSC_MODE_COUNT; m++) {
		at += round_up(cfg->seq[m].len, 2U);
	}
	if (at > (words * 2U)) {
		ERROR("RSC: %u commands do not fit %u words\n", at, words);
		return -ENOMEM;
	}

	at = 0U;
	for (unsigned int m = 0U; m < QTI_RSC_MODE_COUNT; m++) {
		seq_start[m] = at * 2U;
		load_seq(at, &cfg->seq[m]);
		at += round_up(cfg->seq[m].len, 2U);
	}

	mmio_clrsetbits_32(RSC_HIDDEN_TCS_CTRL, RSC_HIDDEN_TCS_OWNER_MASK,
			   RSC_HIDDEN_TCS_OWNER_HLOS);
	rsc_ready = true;
	qti_rsc_set_mode(QTI_RSC_MODE_IDLE);

	return 0;
}

bool qti_rsc_has_mode(enum qti_rsc_mode mode)
{
	assert(mode < QTI_RSC_MODE_COUNT);

	return rsc_ready && (qti_rsc_cfg.seq[mode].len != 0U);
}

/*
 * Select the sequence the apps RSC runs on its next hand-off; a mode it
 * does not have is ignored.
 */
void qti_rsc_set_mode(enum qti_rsc_mode mode)
{
	const struct qti_rsc_seq *seq = &qti_rsc_cfg.seq[mode];

	if (!qti_rsc_has_mode(mode)) {
		return;
	}

	for (size_t i = 0U; i < seq->br_count; i++) {
		assert(seq->br[i].idx < RSC_SEQ_BR_COUNT);
		mmio_write_32(RSC_SEQ_BR_ADDR(seq->br[i].idx),
			      seq_start[mode] + seq->br[i].addr);
	}

	mmio_write_32(RSC_SEQ_OVERRIDE_START_ADDR,
		      RSC_SEQ_OVERRIDE_VALID | seq_start[mode]);
}
