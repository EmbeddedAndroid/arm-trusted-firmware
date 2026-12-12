/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_PLATFORM_PM_H
#define QTI_PLATFORM_PM_H

#include <arch.h>

#define QTI_PWR_LVL0				MPIDR_AFFLVL0
#define QTI_PWR_LVL1				MPIDR_AFFLVL1
#define QTI_PWR_LVL2				MPIDR_AFFLVL2
#define QTI_PWR_LVL3				MPIDR_AFFLVL3

/*
 * Local power states, numbered as in the power_state values of the device
 * tree. STB is a WFI. In C4 the NCC powers the core down and keeps its
 * context, and the core resumes after its WFI: to PSCI a retention state.
 * CPU_OFF uses the off states.
 */
#define QTI_LOCAL_STATE_RUN			0
#define QTI_LOCAL_STATE_STB			1
#define QTI_LOCAL_STATE_C4			4
#define QTI_LOCAL_STATE_OFF			6
#define QTI_LOCAL_STATE_DEEPOFF			7

#define PLAT_MAX_RET_STATE			QTI_LOCAL_STATE_C4
#define PLAT_MAX_OFF_STATE			QTI_LOCAL_STATE_DEEPOFF

/*
 * Domain states of the device tree: CL5 in the four-bit cluster field, and
 * SS3 (domain-sleep-0) as 0xc3 in the eight-bit system field, bits [15:8].
 */
#define QTI_DT_STATE_CL5			5
#define QTI_DT_STATE_SS3			0xc3

/*
 * CX rail, then one Oryon cluster of eight cores: MPIDR Aff2 is 0 and
 * Aff1 the core.
 */
#define PLAT_CLUSTER_COUNT			1
#define PLAT_CORE_COUNT_PER_CLUSTER		8
#define PLATFORM_CORE_COUNT			(PLAT_CLUSTER_COUNT * \
						 PLAT_CORE_COUNT_PER_CLUSTER)
#define PLAT_MAX_PWR_LVL			2

#define PLAT_TREE_DESC				\
{						\
	1, /* CX rail */			\
	PLAT_CLUSTER_COUNT,			\
	PLAT_CORE_COUNT_PER_CLUSTER,		\
}

#define PLAT_RAIL_COUNT_IDX			(0U)
#define PLAT_CLUSTER_COUNT_IDX			(1U)
#define PLAT_CLUSTER_CORE_COUNT_START_IDX	(2U)

/* CPU_OFF parks the core in BL31 (see plat_qti_cpu_park()). */
#define PLAT_QTI_CPU_PARK			1

#endif /* QTI_PLATFORM_PM_H */
