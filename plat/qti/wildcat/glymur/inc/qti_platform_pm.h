/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_PLATFORM_PM_H
#define QTI_PLATFORM_PM_H

#include <arch.h>

#include <wildcat_ncc_pm.h>

#define QTI_PWR_LVL0				MPIDR_AFFLVL0
#define QTI_PWR_LVL1				MPIDR_AFFLVL1
#define QTI_PWR_LVL2				MPIDR_AFFLVL2
#define QTI_PWR_LVL3				MPIDR_AFFLVL3

/*
 * PDC, RSC, then Oryon clusters of six cores: three on Glymur, the first two
 * on Mahua (GLYMUR_CLUSTER_COUNT). MPIDR Aff2 is the cluster and Aff1 the
 * core.
 */
#define PLAT_CLUSTER_COUNT			GLYMUR_CLUSTER_COUNT
#if (PLAT_CLUSTER_COUNT != 2) && (PLAT_CLUSTER_COUNT != 3)
#error "GLYMUR_CLUSTER_COUNT must be 2 (Mahua) or 3 (Glymur)"
#endif
#define PLAT_CORE_COUNT_PER_CLUSTER		6
#define PLATFORM_CORE_COUNT			(PLAT_CLUSTER_COUNT * \
						 PLAT_CORE_COUNT_PER_CLUSTER)
#define PLAT_MAX_PWR_LVL			3

#if PLAT_CLUSTER_COUNT == 3
#define PLAT_TREE_DESC				\
{						\
	1, /* PDC */				\
	1, /* RSC */				\
	PLAT_CLUSTER_COUNT,			\
	PLAT_CORE_COUNT_PER_CLUSTER,		\
	PLAT_CORE_COUNT_PER_CLUSTER,		\
	PLAT_CORE_COUNT_PER_CLUSTER,		\
}
#else
#define PLAT_TREE_DESC				\
{						\
	1, /* PDC */				\
	1, /* RSC */				\
	PLAT_CLUSTER_COUNT,			\
	PLAT_CORE_COUNT_PER_CLUSTER,		\
	PLAT_CORE_COUNT_PER_CLUSTER,		\
}
#endif

#define PLAT_CLUSTER_COUNT_IDX			(2U)
#define PLAT_CLUSTER_CORE_COUNT_START_IDX	(3U)

#endif /* QTI_PLATFORM_PM_H */
