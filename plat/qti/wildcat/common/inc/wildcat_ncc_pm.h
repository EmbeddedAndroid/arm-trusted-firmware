/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef WILDCAT_NCC_PM_H
#define WILDCAT_NCC_PM_H

/*
 * PSCI back-end of the Oryon SoCs whose CPUCP starts each core once and whose
 * cluster NCC powers a core down at CPU_OFF (wildcat_ncc_pm.c). The
 * platform's qti_platform_pm.h includes this and adds its topology; its
 * <chipset>_def.h gives PLAT_NCC_ARCH_BASE, PLAT_NCC_CLUSTER_STRIDE and
 * PLAT_NCC_C4_SHIFT.
 */

/*
 * State ID fields of the device tree idle states, one nibble per level from
 * the core up: CPU C4 0x00000004, cluster CL4 0x01000044 and CL5 0x01000054,
 * and the system state 0x0200c354 (RSC 3, PDC 0xc).
 */
#define QTI_PSTATE_ID_C4			0x4
#define QTI_PSTATE_ID_CL4			0x4
#define QTI_PSTATE_ID_CL5			0x5
#define QTI_PSTATE_ID_RSC			0x3
#define QTI_PSTATE_ID_PDC			0xc

/*
 * Local power states. PSCI's OS-initiated coordination denies a domain a
 * state numerically above the state of any of its children, so they are
 * ordered system, RSC, cluster, core rather than numbered after the State
 * IDs (plat_qti_local_state). All are standby states. The power-down states
 * are only used by CPU_OFF.
 */
#define QTI_LOCAL_STATE_PDC_RET			0x1
#define QTI_LOCAL_STATE_RSC_RET			0x2
#define QTI_LOCAL_STATE_CL4			0x3
#define QTI_LOCAL_STATE_CL5			0x4
#define QTI_LOCAL_STATE_STB			0x5
#define QTI_LOCAL_STATE_OFF			0xd
#define QTI_LOCAL_STATE_DEEPOFF			0xe

#define QTI_PLAT_LOCAL_STATE

/* The device tree State IDs keep the last-at-level field in bits [27:24]. */
#define QTI_LAST_AT_PLVL_SHIFT			24

#define PLAT_MAX_RET_STATE			QTI_LOCAL_STATE_STB
#define PLAT_MAX_OFF_STATE			QTI_LOCAL_STATE_DEEPOFF

/* CPU_OFF ends in plat_qti_pwr_domain_pwr_down. */
#define PLAT_QTI_PWR_DOMAIN_PWR_DOWN

#ifndef __ASSEMBLER__
#include <stdbool.h>
#include <stdint.h>

#include <arch_helpers.h>

int wildcat_ncc_cpu_on_check(u_register_t mpidr);
bool wildcat_ncc_cpu_wake(u_register_t mpidr, int core_pos);
int wildcat_ncc_cpu_start(u_register_t mpidr, int core_pos);
void wildcat_ncc_cpu_on_finish(int core_pos);
void wildcat_ncc_pwr_cfg1_set(u_register_t mpidr, uint64_t bits, bool set);
#endif

#endif /* WILDCAT_NCC_PM_H */
