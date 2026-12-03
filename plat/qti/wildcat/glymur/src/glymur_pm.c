/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>
#include <stdint.h>

#include <arch_helpers.h>
#include <bl31/interrupt_mgmt.h>
#include <common/debug.h>
#include <drivers/arm/gic_common.h>
#include <drivers/arm/gicv3.h>
#include <drivers/delay_timer.h>
#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/cpucp/cpucp.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <lib/spinlock.h>
#include <lib/utils_def.h>
#include <plat/common/platform.h>

#include <glymur_plat.h>
#include <platform_def.h>
#include <qti_plat.h>
#include <wildcat_ncc_pm.h>

/*
 * PDP boot cookies, one per cluster. The PDP of a cluster reports its own
 * boot in bits [31:30] of the first word and, for each core CPUCP has just
 * powered up, its per-core setup done in core_init_done, bits [23:16]. They
 * are valid once the cookie holds its magic.
 */
#define PDP_COOKIE_STATUS		0x0U
#define PDP_COOKIE_BOOT_STATUS_SHIFT	30U
#define PDP_COOKIE_BOOT_SUCCESS		2U
#define PDP_COOKIE_CORE_INIT_DONE(c)	BIT_32(16U + (c))
#define PDP_COOKIE_INIT_CODE		0x30U
#define PDP_COOKIE_MAGIC		0xabcd9876U
#define PDP_CORE_INIT_TIMEOUT_US	100000U

#define CPUCP_SYSINI_DONE		0xffU
#define CPUCP_SYSINI_SYNC		0xfdU
#define CPUCP_SYSINI_TIMEOUT_US		2000000U

/* NCC_PWR_CFG1 low-power enables of a six-core cluster's NCC_ARCH block. */
#define NCC_PWR_CFG1_OK2ENTERC3(c)	BIT_64(c)
#define NCC_PWR_CFG1_OK2ENTERC4(c)	BIT_64(PLAT_NCC_C4_SHIFT + (c))
#define NCC_PWR_CFG1_OK2ENTERCL3LITE	BIT_64(16)
#define NCC_PWR_CFG1_OK2ENTERCL3	BIT_64(17)
#define NCC_PWR_CFG1_OK2ENTERCL4	BIT_64(18)

/* Set once the CPUCP handshake is complete: no core is started before. */
static bool cpucp_ready;

/*
 * The last core started in each cluster. CPUCP refuses to power up a core
 * while the cluster's PDP still sets up the one before, so CPU_ON calls
 * that start a core are serialised, and wait for that one first.
 */
static spinlock_t cpucp_lock;
static u_register_t cluster_last_on[PLAT_CLUSTER_COUNT] = {
	[0 ... PLAT_CLUSTER_COUNT - 1] = PSCI_INVALID_MPIDR
};

static bool pdp_cookie_valid(uintptr_t cookie)
{
	return mmio_read_32(cookie + PDP_COOKIE_INIT_CODE) == PDP_COOKIE_MAGIC;
}

static bool pdp_wait_core_init(u_register_t mpidr)
{
	uintptr_t cookie = QTI_PDP_BOOT_COOKIE_BASE +
			   (MPIDR_AFFLVL2_VAL(mpidr) * QTI_PDP_BOOT_COOKIE_STRIDE);
	uint32_t done = PDP_COOKIE_CORE_INIT_DONE(MPIDR_AFFLVL1_VAL(mpidr));
	uint64_t timeout = timeout_init_us(PDP_CORE_INIT_TIMEOUT_US);

	while (!pdp_cookie_valid(cookie) ||
	       ((mmio_read_32(cookie + PDP_COOKIE_STATUS) & done) == 0U)) {
		if (timeout_elapsed(timeout)) {
			WARN("PDP: core 0x%lx not ready (0x%x)\n", mpidr,
			     mmio_read_32(cookie + PDP_COOKIE_STATUS));
			return false;
		}
	}

	return true;
}

/*
 * Wait for CPUCP to report @want, with the boot core in WFI between reads,
 * woken every millisecond by the secure physical timer, whose interrupt
 * stays masked.
 */
static uint32_t cpucp_wait_sysini(uint32_t want)
{
	uint64_t tick = read_cntfrq_el0() / 1000U;
	uint64_t timeout = timeout_init_us(CPUCP_SYSINI_TIMEOUT_US);
	uint32_t state;

	plat_ic_set_interrupt_type(PLAT_INT_ID_SEC_TIMER_PPI, INTR_TYPE_EL3);
	plat_ic_set_interrupt_priority(PLAT_INT_ID_SEC_TIMER_PPI,
				       GIC_HIGHEST_SEC_PRIORITY);
	plat_ic_enable_interrupt(PLAT_INT_ID_SEC_TIMER_PPI);
	do {
		write_cntps_tval_el1(tick);
		write_cntps_ctl_el1(CNTP_CTL_ENABLE_MASK);
		isb();
		wfi();
		state = mmio_read_32(QTI_CPUCP_SYSINI_STATE);
	} while ((state != want) && !timeout_elapsed(timeout));
	write_cntps_ctl_el1(0U);
	isb();
	plat_ic_disable_interrupt(PLAT_INT_ID_SEC_TIMER_PPI);

	return state;
}

/*
 * One-time handshake with CPUCP on the boot core: wait until CPUCP reports
 * its part of the CPU subsystem init done, ring it, and wait until it
 * answers. Until then CPUCP does not boot the PDPs, and a core of cluster
 * 1 or 2 that CPUCP powers up hangs the SoC about a second later. CPUCP
 * then boots the boot cluster's PDP: a core powered up while it still
 * boots makes that boot fail, so let it finish. Without the handshake no
 * core is started.
 */
void glymur_cpucp_sysini_sync(void)
{
	uintptr_t cookie = QTI_PDP_BOOT_COOKIE_BASE;
	uint64_t timeout = timeout_init_us(CPUCP_SYSINI_TIMEOUT_US);
	uint32_t state;

	while ((state = mmio_read_32(QTI_CPUCP_SYSINI_STATE)) < CPUCP_SYSINI_DONE) {
		if (timeout_elapsed(timeout)) {
			ERROR("CPUCP: CPU subsystem init not done (0x%x)\n", state);
			return;
		}
	}

	mmio_write_32(QTI_CPUCP_AP2CPUCP_CMD, 1U);
	state = cpucp_wait_sysini(CPUCP_SYSINI_SYNC);
	if (state != CPUCP_SYSINI_SYNC) {
		ERROR("CPUCP: no answer to the APSS handshake (0x%x)\n", state);
		return;
	}

	timeout = timeout_init_us(CPUCP_SYSINI_TIMEOUT_US);
	while (!pdp_cookie_valid(cookie) ||
	       ((mmio_read_32(cookie + PDP_COOKIE_STATUS) >>
		 PDP_COOKIE_BOOT_STATUS_SHIFT) != PDP_COOKIE_BOOT_SUCCESS)) {
		if (timeout_elapsed(timeout)) {
			ERROR("PDP0: boot not complete (0x%x)\n",
			      mmio_read_32(cookie + PDP_COOKIE_STATUS));
			return;
		}
	}
	cpucp_ready = true;
}

int plat_qti_pwr_domain_on(u_register_t mpidr, int core_pos)
{
	unsigned int cluster = (unsigned int)MPIDR_AFFLVL2_VAL(mpidr);
	int ret = wildcat_ncc_cpu_on_check(mpidr);

	if (ret != PSCI_E_SUCCESS) {
		return ret;
	}

	if (!cpucp_ready) {
		return PSCI_E_INTERN_FAIL;
	}

	if (wildcat_ncc_cpu_wake(mpidr, core_pos)) {
		return PSCI_E_SUCCESS;
	}

	spin_lock(&cpucp_lock);
	if ((cluster_last_on[cluster] != PSCI_INVALID_MPIDR) &&
	    !pdp_wait_core_init(cluster_last_on[cluster])) {
		spin_unlock(&cpucp_lock);
		ERROR("CPU_ON 0x%lx: the cluster's last core is not set up\n",
		      mpidr);
		return PSCI_E_INTERN_FAIL;
	}
	ret = wildcat_ncc_cpu_start(mpidr, core_pos);
	if (ret == PSCI_E_SUCCESS) {
		cluster_last_on[cluster] = mpidr;
	}
	spin_unlock(&cpucp_lock);

	return ret;
}

void plat_qti_pwr_domain_on_finish(int core_pos, const uint8_t *states)
{
	(void)states;

	(void)pdp_wait_core_init(read_mpidr_el1());
	glymur_ncc_lpm_off();
	wildcat_ncc_cpu_on_finish(core_pos);
}

/*
 * XBL leaves the NCC C3/C4 enables set for cores and the CL3/CL4 enables for
 * the clusters, which lets the NCC take idle cores and the cluster into those
 * states on its own. BL31 implements none of them, and normal-world accesses
 * to the cluster CoreSight blocks can then abort. Clear them for the calling
 * core and its cluster; CPU_OFF sets the core bits again.
 */
void glymur_ncc_lpm_off(void)
{
	unsigned int core = (unsigned int)MPIDR_AFFLVL1_VAL(read_mpidr_el1());

	wildcat_ncc_pwr_cfg1_set(read_mpidr_el1(),
				 NCC_PWR_CFG1_OK2ENTERC4(core) |
				 NCC_PWR_CFG1_OK2ENTERC3(core) |
				 NCC_PWR_CFG1_OK2ENTERCL4 |
				 NCC_PWR_CFG1_OK2ENTERCL3 |
				 NCC_PWR_CFG1_OK2ENTERCL3LITE, false);
}
