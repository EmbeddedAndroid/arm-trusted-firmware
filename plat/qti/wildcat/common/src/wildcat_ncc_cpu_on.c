/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <arch_helpers.h>
#include <lib/psci/psci.h>

#include <qti_plat.h>
#include <wildcat_ncc_pm.h>

/*
 * CPU_ON for the platforms whose CPUCP needs nothing more than the power-on
 * request to start a core (wildcat_ncc_pm.c).
 */
int plat_qti_pwr_domain_on(u_register_t mpidr, int core_pos)
{
	int ret = wildcat_ncc_cpu_on_check(mpidr);

	if (ret != PSCI_E_SUCCESS) {
		return ret;
	}

	if (wildcat_ncc_cpu_wake(mpidr, core_pos)) {
		return PSCI_E_SUCCESS;
	}

	return wildcat_ncc_cpu_start(mpidr, core_pos);
}

void plat_qti_pwr_domain_on_finish(int core_pos, const uint8_t *states)
{
	(void)states;

	wildcat_ncc_cpu_on_finish(core_pos);
}
