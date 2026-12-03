/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>
#include <stdint.h>

#include <arch_helpers.h>
#include <bl31/bl31.h>
#include <common/debug.h>
#include <drivers/arm/gic_common.h>
#include <drivers/arm/gicv3.h>
#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/cpucp/cpucp.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <lib/spinlock.h>
#include <lib/utils_def.h>
#include <plat/common/platform.h>

#include <platform_def.h>
#include <qti_plat.h>
#include <wildcat_ncc_pm.h>

/* Per-core ok2EnterC3 and ok2EnterC4 bits in the cluster's NCC_ARCH block. */
#define NCC_PWR_CFG1			0x290U
#define NCC_PWR_CFG1_OK2ENTERC3(c)	BIT_64(c)
#define NCC_PWR_CFG1_OK2ENTERC4(c)	BIT_64(PLAT_NCC_C4_SHIFT + (c))

#ifndef PLAT_CLUSTER_CORE_COUNT
#define PLAT_CLUSTER_CORE_COUNT(cluster)	PLAT_CORE_COUNT_PER_CLUSTER
#endif

/*
 * CPUCP starts a core with a POWER_STATE_SET, after which it fetches from
 * its cluster's NCC_RVBAR. It starts a core only the first time; one turned
 * off since then is woken as below.
 */
static bool cpu_started[PLATFORM_CORE_COUNT];

/* Set by CPU_ON once the core is off; the core reads it with its MMU off. */
struct cpu_wake {
	uint32_t req;
} __aligned(CACHE_WRITEBACK_GRANULE);

static struct cpu_wake cpu_wake_req[PLATFORM_CORE_COUNT];

static void cpu_wake_req_set(unsigned int core_pos, uint32_t req)
{
	cpu_wake_req[core_pos].req = req;
	flush_dcache_range((uintptr_t)&cpu_wake_req[core_pos],
			   sizeof(cpu_wake_req[core_pos]));
}

/* NCC_PWR_CFG1 holds the bits of every core of the cluster. */
static spinlock_t ncc_lock;

void wildcat_ncc_pwr_cfg1_set(u_register_t mpidr, uint64_t bits, bool set)
{
	uintptr_t cfg = PLAT_NCC_ARCH_BASE +
			(MPIDR_AFFLVL2_VAL(mpidr) * PLAT_NCC_CLUSTER_STRIDE) +
			NCC_PWR_CFG1;

	spin_lock(&ncc_lock);
	if (set) {
		mmio_setbits_64(cfg, bits);
	} else {
		mmio_write_64(cfg, mmio_read_64(cfg) & ~bits);
	}
	spin_unlock(&ncc_lock);
}

static void ncc_c4_allow(u_register_t mpidr, bool allow)
{
	unsigned int core = (unsigned int)MPIDR_AFFLVL1_VAL(mpidr);

	wildcat_ncc_pwr_cfg1_set(mpidr, NCC_PWR_CFG1_OK2ENTERC4(core) |
					NCC_PWR_CFG1_OK2ENTERC3(core), allow);
}

/*
 * The core position ignores Aff0 and Aff3 and strides by
 * PLAT_CORE_COUNT_PER_CLUSTER cores per cluster, so it also accepts MPIDRs
 * no core has. A core fused off on the part is refused as well.
 */
int wildcat_ncc_cpu_on_check(u_register_t mpidr)
{
	unsigned int core = (unsigned int)MPIDR_AFFLVL1_VAL(mpidr);
	unsigned int cluster = (unsigned int)MPIDR_AFFLVL2_VAL(mpidr);
	uint32_t disabled;

	if ((MPIDR_AFFLVL0_VAL(mpidr) != 0U) ||
	    (MPIDR_AFFLVL3_VAL(mpidr) != 0U) ||
	    (cluster >= PLAT_CLUSTER_COUNT) ||
	    (core >= PLAT_CLUSTER_CORE_COUNT(cluster))) {
		return PSCI_E_INVALID_PARAMS;
	}

	/* Without the SMEM cluster array every core is taken as present. */
	if ((chipinfo_get_disabled_cpus(cluster, &disabled) ==
	     CHIPINFO_SUCCESS) && ((disabled & BIT_32(core)) != 0U)) {
		return PSCI_E_INVALID_PARAMS;
	}

	return PSCI_E_SUCCESS;
}

/*
 * A core turned off sits in NCC C4, or in the WFI before it: the wake-up SGI
 * powers it up and it warm boots from NCC_RVBAR, or the request lets it leave
 * its WFI loop. Returns false for a core CPUCP has not started yet.
 */
bool wildcat_ncc_cpu_wake(u_register_t mpidr, int core_pos)
{
	if (!cpu_started[core_pos]) {
		return false;
	}

	/*
	 * CPU_OFF powered the core's redistributor down, which the SGI needs.
	 * The core probed its frame in gic_pcpu_init() before it could be
	 * turned off.
	 */
	gicv3_rdistif_on((unsigned int)core_pos);

	cpu_wake_req_set((unsigned int)core_pos, 1U);
	dsbsy();
	plat_ic_raise_el3_sgi(PLAT_INT_ID_CPU_WAKEUP_SGI, mpidr);

	return true;
}

/* Have CPUCP start a core for the first time. */
int wildcat_ncc_cpu_start(u_register_t mpidr, int core_pos)
{
	int ret = cpucp_core_power_set(mpidr, true);

	if (ret != 0) {
		ERROR("CPUCP: power-on of 0x%lx failed: %d\n", mpidr, ret);
		return PSCI_E_INTERN_FAIL;
	}
	cpu_started[core_pos] = true;

	return PSCI_E_SUCCESS;
}

void wildcat_ncc_cpu_on_finish(int core_pos)
{
	ncc_c4_allow(read_mpidr_el1(), false);

	/*
	 * The wake-up SGI of a CPU_ON after CPU_OFF has done its job. A first
	 * start sends none, and the core's redistributor frame is only probed
	 * later, by gic_pcpu_init().
	 */
	if (cpu_wake_req[core_pos].req != 0U) {
		gicv3_clear_interrupt_pending(PLAT_INT_ID_CPU_WAKEUP_SGI,
					      (unsigned int)core_pos);
		cpu_wake_req_set((unsigned int)core_pos, 0U);
	}
}

int plat_qti_pwr_psci_init(uintptr_t warmboot_entry)
{
	(void)warmboot_entry;

	/* The boot core was started by the boot firmware. */
	cpu_started[plat_my_core_pos()] = true;

	return PSCI_E_SUCCESS;
}

/*
 * Have the NCC power the core down: with the core's ok2EnterC4 and
 * ok2EnterC3 bits set in NCC_PWR_CFG1, the NCC collapses the core once it
 * is in its last WFI. Any pending SGI or PPI other than the wake-up SGI
 * keeps the core out of C4, so only that one stays enabled; CPU_ON sends
 * it. The core clears its bits again once it is back (on-finish).
 */
void plat_qti_pwr_domain_off(const uint8_t *states)
{
	unsigned int core_pos = plat_my_core_pos();
	unsigned int id;

	(void)states;

	for (id = 0U; id < MIN_SPI_ID; id++) {
		if (id != PLAT_INT_ID_CPU_WAKEUP_SGI) {
			gicv3_disable_interrupt(id, core_pos);
		}
	}
	gicv3_enable_interrupt(PLAT_INT_ID_CPU_WAKEUP_SGI, core_pos);

	ncc_c4_allow(read_mpidr_el1(), true);
	dsbsy();
}

/*
 * The core's last WFI of CPU_OFF. Enter the warm boot path once CPU_ON has
 * asked for the core, with the MMU and caches off as at reset, whether the
 * core resumes here or restarts from NCC_RVBAR after C4. Any other wake-up
 * is spurious: go back to WFI.
 */
void plat_qti_pwr_domain_pwr_down(const psci_power_state_t *target_state)
{
	uintptr_t req = (uintptr_t)&cpu_wake_req[plat_my_core_pos()].req;

	(void)target_state;

	dsbsy();
	disable_mmu_icache_el3();
	while (mmio_read_32(req) == 0U) {
		wfi();
	}

	bl31_warm_entrypoint();
	panic();
}

void plat_qti_pwr_domain_suspend(const uint8_t *states)
{
	(void)states;
}

/* Every idle state is a retention state: the redistributor keeps its setup. */
void plat_qti_pwr_domain_suspend_finish(const uint8_t *states)
{
	(void)states;
}

/*
 * The idle states of the device trees: CPU C4, cluster CL4 and CL5 and the
 * system state, all entered with a WFI and coordinated by PSCI. Deeper
 * hardware retention is not programmed.
 */
const unsigned int *plat_qti_pm_idle_states(void)
{
	static const unsigned int idle_states[] = {
		qti_make_pwrstate_lvl0(QTI_PSTATE_ID_C4,
				       PSTATE_TYPE_STANDBY),
		qti_make_pwrstate_lvl1(QTI_PSTATE_ID_CL4,
				       QTI_PSTATE_ID_C4,
				       PSTATE_TYPE_STANDBY),
		qti_make_pwrstate_lvl1(QTI_PSTATE_ID_CL5,
				       QTI_PSTATE_ID_C4,
				       PSTATE_TYPE_STANDBY),
		qti_make_pwrstate_lvl3(QTI_PSTATE_ID_PDC,
				       QTI_PSTATE_ID_RSC,
				       QTI_PSTATE_ID_CL5,
				       QTI_PSTATE_ID_C4,
				       PSTATE_TYPE_STANDBY),
		0,
	};

	return idle_states;
}

/* A State ID field of a valid idle state (above) as a local power state. */
unsigned int plat_qti_local_state(unsigned int lvl, unsigned int id)
{
	switch (lvl) {
	case QTI_PWR_LVL0:
		if (id == QTI_PSTATE_ID_C4) {
			return QTI_LOCAL_STATE_STB;
		}
		break;
	case QTI_PWR_LVL1:
		if (id == QTI_PSTATE_ID_CL4) {
			return QTI_LOCAL_STATE_CL4;
		}
		if (id == QTI_PSTATE_ID_CL5) {
			return QTI_LOCAL_STATE_CL5;
		}
		break;
	case QTI_PWR_LVL2:
		if (id == QTI_PSTATE_ID_RSC) {
			return QTI_LOCAL_STATE_RSC_RET;
		}
		break;
	case QTI_PWR_LVL3:
		if (id == QTI_PSTATE_ID_PDC) {
			return QTI_LOCAL_STATE_PDC_RET;
		}
		break;
	default:
		break;
	}

	return PSCI_LOCAL_STATE_RUN;
}
