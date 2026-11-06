/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef GLYMUR_PLAT_H
#define GLYMUR_PLAT_H

/* Cold boot handshake with CPUCP; CPU_ON fails until it has completed. */
void glymur_cpucp_sysini_sync(void);
/* Keep the NCC from taking the calling core or its cluster into a LPM. */
void glymur_ncc_lpm_off(void);

#endif /* GLYMUR_PLAT_H */
