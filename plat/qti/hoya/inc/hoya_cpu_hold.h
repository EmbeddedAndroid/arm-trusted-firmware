/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef HOYA_CPU_HOLD_H
#define HOYA_CPU_HOLD_H

#include <stdbool.h>

/*
 * Where nothing completes the power-down request of a core turned off, the
 * platform parks such cores in BL31 (cpu_hold.mk): it marks a core retiring
 * in its pwr_domain_off, clears the mark in its pwr_domain_suspend and asks
 * plat_qti_cpu_hold_release at CPU_ON whether the core only has to leave the
 * pen. The pen ends CPU_OFF in plat_qti_pwr_domain_pwr_down.
 */
void plat_qti_cpu_hold_retire(unsigned int core_pos);
void plat_qti_cpu_hold_suspend(unsigned int core_pos);
bool plat_qti_cpu_hold_release(unsigned int core_pos);

#endif /* HOYA_CPU_HOLD_H */
