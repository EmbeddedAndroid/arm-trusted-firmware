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
#include <drivers/arm/gicv3.h>
#include <drivers/delay_timer.h>
#include <lib/cassert.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <lib/spinlock.h>
#include <lib/utils_def.h>
#include <plat/common/platform.h>

#include <platform_def.h>
#include <qti_plat.h>

#define NCC_PWR_CFG1				0x290U
#define NCC_RVBAR				0x328U
#define NCC_PWR_CTL3				0x410U
#define NCC_PWR_CTL3_CORFRCCPURVBAR(core)	BIT_64(core)

/*
 * NCC_PWR_CFG1 low-power enables: ok2EnterC3 (7:0) and ok2EnterC4 (15:8)
 * per core, ok2EnterCL3Lite, CL3 and CL4 (16, 17, 18) for the cluster.
 */
#define NCC_PWR_CFG1_OK2ENTERC3(core)		BIT_64(core)
#define NCC_PWR_CFG1_OK2ENTERC4(core)		BIT_64(8U + (core))
#define NCC_PWR_CFG1_LPM_EN			GENMASK_64(18, 0)

/*
 * CPUCP secure SCMI channel (shared memory transport, 1 KB), rung through
 * the OSM_IPC bit of the APSS TZ IPC register. The CPUCP firmware places
 * the channel, so a CPUCP firmware with another layout needs this address
 * changed. CPUCP powers a core up on a power domain POWER_STATE_SET for
 * domain (cluster << 8) | core, state ON (0); the core then fetches from
 * its cluster's NCC_RVBAR.
 */
#define CPUCP_SCMI_SEC_CH			0x18b32c00U
#define CPUCP_SCMI_CH_SIZE			0x400U
#define CPUCP_SCMI_CH_STATUS			0x4U
#define CPUCP_SCMI_CH_STATUS_FREE		BIT_32(0)
#define CPUCP_SCMI_CH_STATUS_ERROR		BIT_32(1)
#define CPUCP_SCMI_CH_FLAGS			0x10U
#define CPUCP_SCMI_CH_LEN			0x14U
#define CPUCP_SCMI_CH_HDR			0x18U
#define CPUCP_SCMI_CH_PAYLOAD			0x1cU
#define CPUCP_DOORBELL				0x17960008U
#define CPUCP_DOORBELL_OSM_IPC			BIT_32(28)
#define CPUCP_SCMI_TIMEOUT_US			10000U
#define SCMI_PWR_DMN_PROTO_ID			0x11U
#define SCMI_PWR_STATE_SET_MSG			0x4U
#define SCMI_PWR_STATE_ON			0x0U
#define SCMI_RESET_PROTO_ID			0x16U
#define SCMI_RESET_MSG				0x4U
#define SCMI_RESET_AUTONOMOUS			BIT_32(0)

/*
 * CPUCP reports its boot in a RISC-V spare register: READY once it waits
 * for the boot core to hand over, HANDED_OVER once that is done.
 */
#define CPUCP_BOOT_STATE			0x1887e030U
#define CPUCP_BOOT_STATE_READY			0xffU
#define CPUCP_BOOT_STATE_HANDED_OVER		0xfdU
/* Implementation-defined SCMI reset state 0x14 */
#define CPUCP_HANDOVER_RESET_STATE		(BIT_32(31) | 0x14U)
#define CPUCP_HANDOVER_TIMEOUT_US		100000U

/* BL31 reaches the channel only through the device mapping. */
CASSERT((CPUCP_SCMI_SEC_CH >= QTI_DEVICE_BASE) &&
	(CPUCP_SCMI_SEC_CH + CPUCP_SCMI_CH_SIZE <=
	 QTI_DEVICE_BASE + QTI_DEVICE_SIZE), assert_cpucp_scmi_ch_mapped);
CASSERT((CPUCP_BOOT_STATE >= QTI_DEVICE_BASE) &&
	(CPUCP_BOOT_STATE + 4U <= QTI_DEVICE_BASE + QTI_DEVICE_SIZE),
	assert_cpucp_boot_state_mapped);

static spinlock_t cpucp_lock;

/*
 * Serialises the read-modify-writes of NCC_PWR_CFG1 and NCC_PWR_CTL3 by the
 * cores. CPUCP also sets a CorfrcCpuRvbar bit in NCC_PWR_CTL3, but only
 * while it powers a core up for CPU_ON, which Linux does one core at a time.
 */
static spinlock_t ncc_lock;

/*
 * The boot firmware and CPUCP power a core up with its CorfrcCpuRvbar bit
 * set, which vectors every power-up of the core to NCC_RVBAR, wake-ups from
 * C4 included. Drop it once the core runs, so that a core woken from C4
 * resumes after its WFI.
 */
static void ncc_core_resume_in_place(void)
{
	unsigned int core = (unsigned int)MPIDR_AFFLVL1_VAL(read_mpidr_el1());
	uintptr_t ctl3 = PLAT_NCC_ARCH_BASE + NCC_PWR_CTL3;

	spin_lock(&ncc_lock);
	mmio_write_64(ctl3, mmio_read_64(ctl3) &
		      ~NCC_PWR_CTL3_CORFRCCPURVBAR(core));
	dsbsy();
	spin_unlock(&ncc_lock);
}

/*
 * C4: with its ok2EnterC3 and ok2EnterC4 bits set, the NCC saves the core's
 * context and powers it down once it is in WFI, and powers it up and
 * resumes it after the WFI on the next interrupt for the core. Both are
 * only set around the WFI of a C4 request, so a WFI standby stays a WFI.
 */
static void ncc_core_c4_allow(bool allow)
{
	unsigned int core = (unsigned int)MPIDR_AFFLVL1_VAL(read_mpidr_el1());
	uintptr_t cfg1 = PLAT_NCC_ARCH_BASE + NCC_PWR_CFG1;
	uint64_t c3c4 = NCC_PWR_CFG1_OK2ENTERC3(core) |
			NCC_PWR_CFG1_OK2ENTERC4(core);

	spin_lock(&ncc_lock);
	if (allow) {
		mmio_setbits_64(cfg1, c3c4);
	} else {
		mmio_write_64(cfg1, mmio_read_64(cfg1) & ~c3c4);
	}
	dsbsy();
	spin_unlock(&ncc_lock);
}

/*
 * Per core: started is set once the core has run (it is only written and
 * read by CPU_ON callers, with caches on); release is set by CPU_ON for a
 * core parked by CPU_OFF and read by that core with its MMU off.
 */
struct hawi_cpu_slot {
	uint32_t started;
	uint32_t release;
} __aligned(CACHE_WRITEBACK_GRANULE);

static struct hawi_cpu_slot hawi_cpu[PLATFORM_CORE_COUNT];

/*
 * Send one message on the CPUCP secure channel and wait for the reply.
 * Returns the SCMI status of the reply, or -1 if the channel is busy, the
 * reply does not come or CPUCP flags a transport error.
 */
static int32_t cpucp_scmi_xfer(uint32_t proto, uint32_t msg,
			       const uint32_t *payload, unsigned int words)
{
	uintptr_t ch = CPUCP_SCMI_SEC_CH;
	uint64_t timeout;
	uint32_t sts;
	int32_t ret = -1;
	unsigned int i;

	spin_lock(&cpucp_lock);
	if ((mmio_read_32(ch + CPUCP_SCMI_CH_STATUS) &
	     CPUCP_SCMI_CH_STATUS_FREE) == 0U) {
		goto out;
	}

	for (i = 0U; i < words; i++) {
		mmio_write_32(ch + CPUCP_SCMI_CH_PAYLOAD + (i * 4U),
			      payload[i]);
	}
	mmio_write_32(ch + CPUCP_SCMI_CH_HDR, msg | (proto << 10));
	mmio_write_32(ch + CPUCP_SCMI_CH_LEN, 4U + (words * 4U));
	mmio_write_32(ch + CPUCP_SCMI_CH_FLAGS, 0U);
	mmio_write_32(ch + CPUCP_SCMI_CH_STATUS, 0U);
	dsbsy();
	mmio_write_32(CPUCP_DOORBELL, CPUCP_DOORBELL_OSM_IPC);

	timeout = timeout_init_us(CPUCP_SCMI_TIMEOUT_US);
	do {
		sts = mmio_read_32(ch + CPUCP_SCMI_CH_STATUS);
		if ((sts & CPUCP_SCMI_CH_STATUS_FREE) != 0U) {
			break;
		}
	} while (!timeout_elapsed(timeout));

	if (((sts & CPUCP_SCMI_CH_STATUS_FREE) != 0U) &&
	    ((sts & CPUCP_SCMI_CH_STATUS_ERROR) == 0U)) {
		ret = (int32_t)mmio_read_32(ch + CPUCP_SCMI_CH_PAYLOAD);
	}
out:
	spin_unlock(&cpucp_lock);

	return ret;
}

static int cpucp_core_on(unsigned int cluster, unsigned int core)
{
	const uint32_t payload[] = {
		0U, (cluster << 8) | core, SCMI_PWR_STATE_ON,
	};

	if (cpucp_scmi_xfer(SCMI_PWR_DMN_PROTO_ID, SCMI_PWR_STATE_SET_MSG,
			    payload, ARRAY_SIZE(payload)) != 0) {
		ERROR("CPUCP: core %u power up failed, status 0x%x\n", core,
		      mmio_read_32(CPUCP_SCMI_SEC_CH + CPUCP_SCMI_CH_STATUS));
		return PSCI_E_INTERN_FAIL;
	}

	return PSCI_E_SUCCESS;
}

/*
 * CPUCP waits for the boot core to hand over at the end of its boot and
 * serves the performance domains of the CPU clusters only after that. The
 * boot core hands over with an autonomous reset of its own domain to a
 * CPUCP specific state. BL31 calls this before it enables any interrupt.
 */
void plat_cpuss_config(void)
{
	uint64_t mpidr = read_mpidr_el1();
	const uint32_t payload[] = {
		((uint32_t)MPIDR_AFFLVL2_VAL(mpidr) << 8) |
		(uint32_t)MPIDR_AFFLVL1_VAL(mpidr),
		SCMI_RESET_AUTONOMOUS, CPUCP_HANDOVER_RESET_STATE,
	};
	uint64_t timeout = timeout_init_us(CPUCP_HANDOVER_TIMEOUT_US);
	uint32_t state;
	int32_t ret;

	do {
		state = mmio_read_32(CPUCP_BOOT_STATE);
	} while ((state != CPUCP_BOOT_STATE_READY) &&
		 (state != CPUCP_BOOT_STATE_HANDED_OVER) &&
		 !timeout_elapsed(timeout));

	if (state == CPUCP_BOOT_STATE_HANDED_OVER) {
		return;
	}
	if (state != CPUCP_BOOT_STATE_READY) {
		ERROR("CPUCP: not ready for the hand-over (0x%x)\n", state);
		return;
	}

	ret = cpucp_scmi_xfer(SCMI_RESET_PROTO_ID, SCMI_RESET_MSG, payload,
			      ARRAY_SIZE(payload));
	if (ret != 0) {
		ERROR("CPUCP: hand-over refused (%d)\n", ret);
		return;
	}

	/*
	 * Wait in WFI until CPUCP acknowledges: polling for it instead ends
	 * in a SoC reset. A CPUCP that never acknowledges hangs the boot.
	 */
	dsbsy();
	do {
		wfi();
		state = mmio_read_32(CPUCP_BOOT_STATE);
	} while (state != CPUCP_BOOT_STATE_HANDED_OVER);
}

/*
 * BL31 finds the core and cluster low-power enables set, which lets the
 * NCC take idle cores and the cluster into those states on its own. BL31
 * implements no cluster state and allows C3 and C4 to a core only around
 * the WFI of a C4 request, so clear them for the whole cluster. CPU_OFF
 * parks cores in BL31 instead of powering them down, so nothing else sets
 * them again.
 */
static void hawi_ncc_lpm_off(void)
{
	uintptr_t cfg = PLAT_NCC_ARCH_BASE + NCC_PWR_CFG1;

	mmio_write_64(cfg, mmio_read_64(cfg) & ~NCC_PWR_CFG1_LPM_EN);
	dsbsy();
}

int plat_qti_pwr_psci_init(uintptr_t warmboot_entry)
{
	hawi_ncc_lpm_off();
	hawi_cpu[plat_my_core_pos()].started = 1U;

	mmio_write_64(PLAT_NCC_ARCH_BASE + NCC_RVBAR, (uint64_t)warmboot_entry);
	dsbsy();

	ncc_core_resume_in_place();

	return PSCI_E_SUCCESS;
}

int plat_qti_pwr_domain_on(u_register_t mpidr, int core_pos)
{
	unsigned int core = (unsigned int)MPIDR_AFFLVL1_VAL(mpidr);
	unsigned int cluster = (unsigned int)MPIDR_AFFLVL2_VAL(mpidr);
	int ret;

	if ((cluster >= PLAT_CLUSTER_COUNT) ||
	    (core >= PLAT_CORE_COUNT_PER_CLUSTER)) {
		return PSCI_E_INVALID_PARAMS;
	}

	/*
	 * gicv3_cpuif_enable() on the new core polls GICR_WAKER.ChildrenAsleep,
	 * which never clears while its redistributor is powered down.
	 */
	gicv3_rdistif_on((unsigned int)core_pos);

	/* CPUCP starts a core once; a core parked by CPU_OFF is released. */
	if (hawi_cpu[core_pos].started != 0U) {
		hawi_cpu[core_pos].release = 1U;
		flush_dcache_range((uintptr_t)&hawi_cpu[core_pos],
				   sizeof(hawi_cpu[core_pos]));
		dsbsy();
		sev();
		return PSCI_E_SUCCESS;
	}

	ret = cpucp_core_on(cluster, core);
	if (ret == PSCI_E_SUCCESS) {
		hawi_cpu[core_pos].started = 1U;
	}

	return ret;
}

void plat_qti_pwr_domain_on_finish(int core_pos, const uint8_t *states)
{
	(void)core_pos;
	(void)states;

	ncc_core_resume_in_place();
	plat_qti_gic_pcpu_init();
}

const unsigned int *plat_qti_pm_idle_states(void)
{
	static const unsigned int idle_states[] = {
		qti_make_pwrstate_lvl0(QTI_LOCAL_STATE_STB,
				       PSTATE_TYPE_STANDBY),
		qti_make_pwrstate_lvl0(QTI_LOCAL_STATE_C4,
				       PSTATE_TYPE_STANDBY),
		qti_make_pwrstate_lvl1(QTI_DT_STATE_CL5, QTI_LOCAL_STATE_C4,
				       PSTATE_TYPE_STANDBY),
		qti_make_pwrstate_lvl2(QTI_DT_STATE_SS3, QTI_DT_STATE_CL5,
				       QTI_LOCAL_STATE_C4, PSTATE_TYPE_STANDBY),
		0,
	};

	return idle_states;
}

/*
 * The cluster and system states of the device tree are entered as core C4
 * only, a shallower state, which PSCI allows: the cluster LPM is not armed.
 * Both become C4 so that PSCI accepts them above cores in C4.
 */
static const qti_pstate_map_t hawi_cluster_states[] = {
	{ .id = QTI_DT_STATE_CL5, .state = QTI_LOCAL_STATE_C4 },
};

static const qti_pstate_map_t hawi_system_states[] = {
	{ .id = QTI_DT_STATE_SS3, .state = QTI_LOCAL_STATE_C4 },
};

static const qti_pstate_field_t hawi_pstate_fields[PLAT_MAX_PWR_LVL + 1] = {
	[QTI_PWR_LVL0] = { .shift = 0U, .width = 4U },
	[QTI_PWR_LVL1] = { .shift = 4U, .width = 4U,
			   .map = hawi_cluster_states,
			   .num_map = ARRAY_SIZE(hawi_cluster_states) },
	[QTI_PWR_LVL2] = { .shift = 8U, .width = 8U,
			   .map = hawi_system_states,
			   .num_map = ARRAY_SIZE(hawi_system_states) },
};

const qti_pstate_field_t *plat_qti_pstate_fields(void)
{
	return hawi_pstate_fields;
}

void plat_qti_cpu_retention_enter(plat_local_state_t cpu_state)
{
	if (cpu_state == QTI_LOCAL_STATE_C4) {
		ncc_core_c4_allow(true);
	}
}

void plat_qti_cpu_retention_exit(plat_local_state_t cpu_state)
{
	if (cpu_state == QTI_LOCAL_STATE_C4) {
		ncc_core_c4_allow(false);
	}
}

void plat_qti_pwr_domain_off(const uint8_t *states)
{
	(void)states;
}

/*
 * CPU_OFF parks the core in BL31 rather than powering it down: PSCI has
 * already disabled its GIC CPU interface and, with hardware assisted
 * coherency, leaves its caches to the hardware. It waits with the MMU off
 * for CPU_ON to release it and then takes the warm boot path as if it had
 * been powered up. The release flag is read and cleared with the data
 * cache off, so the releasing core cleans it to the PoC.
 */
void __dead2 plat_qti_cpu_park(const psci_power_state_t *target_state)
{
	struct hawi_cpu_slot *slot = &hawi_cpu[plat_my_core_pos()];

	(void)target_state;

	disable_mmu_icache_el3();
	while (mmio_read_32((uintptr_t)&slot->release) == 0U) {
		wfe();
	}
	mmio_write_32((uintptr_t)&slot->release, 0U);
	dsbsy();

	bl31_warm_entrypoint();
	panic();
}

void plat_qti_pwr_domain_suspend(const uint8_t *states)
{
	(void)states;
}

void plat_qti_pwr_domain_suspend_finish(const uint8_t *states)
{
	/* A core back from a retention state kept its redistributor setup. */
	if (is_local_state_off(states[QTI_PWR_LVL0]) != 0) {
		plat_qti_gic_pcpu_init();
	}
}
