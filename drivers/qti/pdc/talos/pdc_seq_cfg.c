/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <drivers/qti/pdc/pdc_seq.h>

static uint8_t apps_cx_ret[] = {
	0xe1,
	0xa1,
	0xa0,
	0xbf,
	0xff,
	0xa5,
	0xa4,
	0xe0,
	0xa6,
	0x84,
	0xbc,
	0xfc,
	0x80,
	0x81,
	0xa7,
	0x87,
	0xe7,
	0x20,
};

static uint8_t apps_cx_ret_aoss[] = {
	0xe1,
	0xa1,
	0xa0,
	0xbf,
	0xff,
	0xa5,
	0xa2,
	0xe0,
	0xa4,
	0xa6,
	0x82,
	0x84,
	0xe2,
	0xbc,
	0xfc,
	0x80,
	0x81,
	0xa7,
	0x87,
	0xe7,
	0x20,
};

static uint8_t apps_branches[PDC_SEQ_BR_ADDR_REG_COUNT] = { 0 };
static uint32_t apps_delays[PDC_SEQ_DELAY_REG_COUNT] = { 0 };

static struct pdc_seq_cfg apps_pdc_cfg = {
	PDC_SEQ_ARRAY(apps_branches),
	PDC_SEQ_ARRAY(apps_delays),
};

static struct pdc_seq_mode apps_pdc_modes[] = {
	{ PDC_SEQ_ARRAY(apps_cx_ret),      1, 0 }, /* mode_id 1: CX retention */
	{ PDC_SEQ_ARRAY(apps_cx_ret_aoss), 3, 0 }, /* mode_id 3: CX retention + AOSS sleep */
};

static struct pdc_seq pdc_seq_instance = {
	PDC_SEQ_APPS,
	&apps_pdc_cfg,
	PDC_SEQ_ARRAY(apps_pdc_modes),
	0x200000U,	/* PDC offset from AOSS base */
	0xA00000U,	/* RSC offset from SS base   */
};

struct pdc_seq *g_pdc_seqs = &pdc_seq_instance;
uint32_t g_pdc_seq_count = 1U;
