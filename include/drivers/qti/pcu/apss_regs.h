/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_APSS_REGS_H
#define QTI_APSS_REGS_H

#include <lib/utils_def.h>

#include <platform_def.h>

/* IPM sequencer blocks: one per core, one per cluster L3 and the parent. */
#define APSS_CPU_IPM(core)		(QTI_APSS_HM_BASE + 0x800000U + \
					 ((core) * 0x10000U))
#define APSS_CL_IPM(cl)			(QTI_APSS_HM_BASE + 0x880000U + \
					 ((cl) * 0x10000U))
#define APSS_PARENT_IPM			(QTI_APSS_HM_BASE + 0x8a0000U)

#define IPM_HEAD_SWITCH_CTL		0x08U
#define IPM_SEQ_FORCE_PWR_CTL_EN	0x1cU
#define IPM_SEQ_FORCE_PWR_CTL_VAL	0x20U
#define IPM_SEQ_CTL			0x24U
#define IPM_SEQ_STS1			0x38U
#define IPM_PCHANNEL_FSM_CTL		0x44U
#define IPM_PCHANNEL_CTLER_STATUS	0x4cU

#define SEQ_CTL_EN			BIT_32(0)
#define SEQ_CTL_PWR_IDX(idx)		((uint32_t)(idx) << 8)
#define SEQ_CTL_START(cmd)		((uint32_t)(cmd) << 16)
#define CPU_SEQ_CTL_RESET		0x400U

/* Sequencer memory shared by the IPM sequencers, four 8-bit commands a word. */
#define APSS_SEQ_MEM(n)			(QTI_APSS_HM_BASE + 0x8c0000U + \
					 ((n) * 4U))

/* SAW4 of each cluster rail. */
#define APSS_SAW4(cl)			(QTI_APSS_HM_BASE + 0x900000U + \
					 ((cl) * 0x1000U))

#define SAW4_SRM_CTL			0x0U
#define SAW4_CFG			0xcU
#define SAW4_SRM_PMIC_DATA(n)		(0x40U + ((n) * 4U))
#define SAW4_VCTL			0x900U
#define SAW4_AVS_CTL			0x904U
#define SAW4_PMIC_STS			0xc18U

#endif /* QTI_APSS_REGS_H */
