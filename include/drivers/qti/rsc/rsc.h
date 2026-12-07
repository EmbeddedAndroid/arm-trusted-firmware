/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_RSC_H
#define QTI_RSC_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <lib/utils_def.h>

/* Apps RSC sequencer memory taken by a sequence, in 16-bit commands. */
#define QTI_RSC_SEQ_CMDS(seq)		round_up(ARRAY_SIZE(seq), 2U)

enum qti_rsc_mode {
	QTI_RSC_MODE_IDLE,
	QTI_RSC_MODE_SS_SLEEP,
	QTI_RSC_MODE_COUNT,
};

/* Branch address @idx of a sequence, as a byte offset into the sequence. */
struct qti_rsc_branch {
	uint8_t idx;
	uint16_t addr;
};

/* A mode without commands is not supported. */
struct qti_rsc_seq {
	const uint16_t *cmds;
	size_t len;
	const struct qti_rsc_branch *br;
	size_t br_count;
};

struct qti_rsc_cfg {
	struct qti_rsc_seq seq[QTI_RSC_MODE_COUNT];
};

extern const struct qti_rsc_cfg qti_rsc_cfg;

#ifdef QTI_RSC_ENABLED
int qti_rsc_init(void);
bool qti_rsc_has_mode(enum qti_rsc_mode mode);
void qti_rsc_set_mode(enum qti_rsc_mode mode);
#else
static inline int qti_rsc_init(void)
{
	return -ENODEV;
}

static inline bool qti_rsc_has_mode(enum qti_rsc_mode mode)
{
	return false;
}

static inline void qti_rsc_set_mode(enum qti_rsc_mode mode)
{
}
#endif

#endif /* QTI_RSC_H */
