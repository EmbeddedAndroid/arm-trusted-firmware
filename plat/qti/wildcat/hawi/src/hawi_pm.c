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
#include <drivers/qti/qtimer/qtimer_ncc.h>
#include <lib/cassert.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <lib/spinlock.h>
#include <lib/utils_def.h>
#include <plat/common/platform.h>

#include <platform_def.h>
#include <qti_plat.h>

#define NCC_BOOT_CFG1				0x260U
#define NCC_BOOT_CFG1_SKIPARCHRESTORE		BIT_64(0)
#define NCC_BOOT_CFG1_OK2ENTERCL5		BIT_64(10)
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
#define NCC_PWR_CFG1_OK2ENTERCL3		BIT_64(17)
#define NCC_PWR_CFG1_OK2ENTERCL4		BIT_64(18)
/* Software power-off of the CAG and CPU SRAM and logic, re-armed after CL5 */
#define NCC_PWR_CFG1_OK2SWOFF			(BIT_64(37) | BIT_64(38) | \
						 BIT_64(43) | BIT_64(44))
/*
 * Cluster LPM controls the downstream BL31 programs for CL5 on Hawi v2
 * (TFA.XF.2.12-00141-HAWI-1). No register description is available here,
 * so the names say where the values come from, not what the fields are.
 */
#define NCC_CL5_CFG				0x748U
#define NCC_CL5_CFG_EN				GENMASK_64(17, 15)
#define NCC_CL_LPM_CTRL_CL5_TRIG		0x18878040U
#define NCC_CL_LPM_CTRL_PWRUP_WAKE		0x18878080U
#define APSS_CL5_CFG				0x17952000U
#define APSS_CL5_CFG_CLR			BIT_32(2)
#define APSS_ALL_CORES_LPM			0x17953004U
#define NCC_UDBG_CFG0				0x19830080U
#define NCC_UDBG_CFG0_CLR			GENMASK_64(55, 50)
#define NCC_UDBG_CFG9				0x198300c8U
#define NCC_UDBG_CFG9_OVR			BIT_64(57)
/* MPAM LLC partition defaults lost with the cluster in CL5 */
#define NCC_MPAM_S_LLC0_PART_SEL		0x19860100U
#define NCC_MPAM_S_LLC3_SLC_SCID		0x19863000U
#define NCC_MPAM_NS_LLC0_PART_SEL		0x19870100U
#define NCC_MPAM_NS_LLC3_SLC_SCID		0x19873000U

/*
 * TEST R1: CPUCP LPM shared memory as the downstream BL31 uses it. CPUCP
 * publishes TINI at +4, BL31 acknowledges at +0; per core n, BL31 writes
 * +0xc + 8n (0 entering C4, 1 running) and waits for CPUCP to clear
 * +0x8 + 8n before it enters C4.
 */
#define CPUCP_LPM_SHM				0x18b33000U
#define CPUCP_LPM_SHM_ACK			0x0U
#define CPUCP_LPM_SHM_MAGIC			0x4U
#define CPUCP_LPM_SHM_BUSY(n)			(0x8U + ((n) * 8U))
#define CPUCP_LPM_SHM_ACTIVE(n)			(0xcU + ((n) * 8U))
#define CPUCP_LPM_TINI				0x494e4954U
/* Cores whose C4 completes the all-cores-in-LPM mask, as the binary reads */
#define APSS_ALL_CORES_LPM_MASK			0x3U

/*
 * TEST: CL5 counts for Linux in the non-secure QTimer frame 6 (disabled in
 * the device tree): CNTP_CVAL lo = exits that found the MPAM LLC3 SCID
 * defaults reset (the cluster was powered down), hi = exits of an armed
 * CL5; CNTV_CVAL lo = cluster requests reaching cl5_enter, hi = requests
 * not armed because a core was not in C4. devmem 0x1781d020/24/30/34.
 */
#define TEST_CL5_FRAME6			0x1781d000U
#define TEST_CL5_LOST			(TEST_CL5_FRAME6 + 0x20U)
#define TEST_CL5_EXITS			(TEST_CL5_FRAME6 + 0x24U)
#define TEST_CL5_REQS			(TEST_CL5_FRAME6 + 0x30U)
#define TEST_CL5_SKIPS			(TEST_CL5_FRAME6 + 0x34U)
#define TEST_CL5_FRAME6_CTL		(TEST_CL5_FRAME6 + 0x2cU)
#define TEST_QTIMER_ACR6		0x17810058U
static uint32_t test_cl5_lost, test_cl5_exits, test_cl5_reqs, test_cl5_skips;

/* CPUCP view of the cluster: the cluster in CL3 or deeper. */
#define CPUCP_LPM_STATE_ON			0x0U
#define CPUCP_LPM_STATE_CL3			0x13U
#define CPUCP_LPM_STATE(prev, next)		(((prev) << 12) | (next))
#define TIMER_DEADLINE_NONE			UINT64_MAX
/* Cluster sleep timer range: a later deadline wakes the cluster early. */
#define CL5_TIMER_MAX_S				3600U

/* EL2 virtual timer (FEAT_VHE): no accessors in arch_helpers.h. */
DEFINE_RENAME_SYSREG_RW_FUNCS(cnthv_ctl_el2, S3_4_C14_C3_1)
DEFINE_RENAME_SYSREG_RW_FUNCS(cnthv_cval_el2, S3_4_C14_C3_2)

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
#define CPUCP_SCMI_TIMEOUT_US			100000U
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

CASSERT((CPUCP_LPM_SHM >= QTI_DEVICE_BASE) &&
	(CPUCP_LPM_SHM + 0x50U <= QTI_DEVICE_BASE + QTI_DEVICE_SIZE),
	assert_cpucp_lpm_shm_mapped);

static spinlock_t cpucp_lock;

static int32_t cpucp_scmi_xfer(uint32_t proto, uint32_t msg,
			       const uint32_t *payload, unsigned int words);

/*
 * Serialises the read-modify-writes of NCC_PWR_CFG1 and NCC_PWR_CTL3 by the
 * cores. CPUCP also sets a CorfrcCpuRvbar bit in NCC_PWR_CTL3, but only
 * while it powers a core up for CPU_ON, which Linux does one core at a time.
 */
static spinlock_t ncc_lock;

/* TEST R1: cores in C4, and the 0x17953004 state, under ncc_lock. */
static uint32_t r1_c4_mask;
static uint32_t r1_apss_lpm;

static bool r1_tini_ok(void)
{
	return (mmio_read_32(CPUCP_LPM_SHM + CPUCP_LPM_SHM_MAGIC) ==
		CPUCP_LPM_TINI) &&
	       (mmio_read_32(CPUCP_LPM_SHM + CPUCP_LPM_SHM_ACK) ==
		CPUCP_LPM_TINI);
}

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

	uint64_t v;

	spin_lock(&ncc_lock);
	v = mmio_read_64(cfg1);
	if (allow) {
		r1_c4_mask |= BIT_32(core);
		if ((r1_apss_lpm == 0U) &&
		    ((r1_c4_mask & APSS_ALL_CORES_LPM_MASK) ==
		     APSS_ALL_CORES_LPM_MASK)) {
			r1_apss_lpm = 1U;
			mmio_write_32(APSS_ALL_CORES_LPM, 1U);
		}
		if (r1_tini_ok()) {
			mmio_write_32(CPUCP_LPM_SHM + CPUCP_LPM_SHM_ACTIVE(core), 0U);
			while (mmio_read_32(CPUCP_LPM_SHM +
					    CPUCP_LPM_SHM_BUSY(core)) != 0U) {
				udelay(1U);
			}
		}
		mmio_write_64(cfg1, v | c3c4);
	} else {
		r1_c4_mask &= ~BIT_32(core);
		if ((r1_apss_lpm != 0U) &&
		    ((APSS_ALL_CORES_LPM_MASK & BIT_32(core)) != 0U)) {
			r1_apss_lpm = 0U;
			mmio_write_32(APSS_ALL_CORES_LPM, 0U);
		}
		if (r1_tini_ok()) {
			mmio_write_32(CPUCP_LPM_SHM + CPUCP_LPM_SHM_ACTIVE(core), 1U);
		}
		mmio_write_64(cfg1, v & ~c3c4);
	}
	spin_unlock(&ncc_lock);
}

/*
 * The earliest deadline of the architected timers this core has enabled.
 * They stop with the cluster in CL5, so the last core moves the earliest
 * of all cores to the cluster sleep timer of the QTimer. Recorded on each
 * C4 entry, also on the PSCI standby path that core-only requests take.
 * shortcut: PSCI marks a core idle before the platform records its
 * deadline, so a last core racing that window misses one deadline and the
 * timer fires late, as with the downstream BL31.
 */
static uint64_t hawi_timer_deadline[PLATFORM_CORE_COUNT];

static uint64_t core_timer_deadline(void)
{
	uint64_t deadline = TIMER_DEADLINE_NONE;

	if ((read_cntp_ctl_el0() & CNTP_CTL_ENABLE_BIT) != 0U) {
		deadline = MIN(deadline, read_cntp_cval_el0());
	}
	if ((read_cntv_ctl_el0() & CNTP_CTL_ENABLE_BIT) != 0U) {
		deadline = MIN(deadline, read_cntv_cval_el0() +
			       read_cntvoff_el2());
	}
	if ((read_cnthp_ctl_el2() & CNTHP_CTL_ENABLE_BIT) != 0U) {
		deadline = MIN(deadline, read_cnthp_cval_el2());
	}
	if ((read_cnthv_ctl_el2() & CNTHP_CTL_ENABLE_BIT) != 0U) {
		deadline = MIN(deadline, read_cnthv_cval_el2());
	}

	return deadline;
}

/* Set from cold boot on once the cluster sleep timer can be used. */
static bool hawi_cl5_ready;

/*
 * Armed by the last core into the cluster idle state, disarmed by the first
 * core out of C4. That core may come back through the PSCI standby path,
 * which holds no PSCI lock and never calls the suspend finisher, so the
 * state has its own lock and is torn down on every C4 exit.
 */
static spinlock_t cl5_lock;

static struct {
	bool armed;
	bool timer;
} hawi_cl5;

static int cpucp_lpm_notify(uint32_t prev, uint32_t next)
{
	uint64_t mpidr = read_mpidr_el1();
	const uint32_t payload[] = {
		0U,
		((uint32_t)MPIDR_AFFLVL2_VAL(mpidr) << 8) |
		(uint32_t)MPIDR_AFFLVL1_VAL(mpidr),
		CPUCP_LPM_STATE(prev, next),
	};

	return cpucp_scmi_xfer(SCMI_PWR_DMN_PROTO_ID, SCMI_PWR_STATE_SET_MSG,
			       payload, ARRAY_SIZE(payload));
}

static bool cl5_timer_start(void)
{
	uint64_t deadline = TIMER_DEADLINE_NONE;
	uint64_t now, freq, us;
	unsigned int core, target = 0U;

	for (core = 0U; core < PLATFORM_CORE_COUNT; core++) {
		if (hawi_timer_deadline[core] < deadline) {
			deadline = hawi_timer_deadline[core];
			target = core;
		}
	}
	if (deadline == TIMER_DEADLINE_NONE) {
		return true;
	}

	freq = read_cntfrq_el0();
	now = read_cntpct_el0();
	if ((freq < 1000U) || (deadline <= now)) {
		return false;
	}
	us = div_round_up(MIN(deadline - now, freq * CL5_TIMER_MAX_S) * 1000U,
			  freq / 1000U);

	if (qti_qtimer_ncc_cl_sleep_timer_start(QTI_TID_QTMR_FR3, us,
						(u_register_t)target <<
						MPIDR_AFF1_SHIFT) != 0) {
		return false;
	}
	hawi_cl5.timer = true;

	return true;
}

/*
 * TEST R1: the downstream BL31 order. The last core into C4 arms CL5 after
 * its own C4 permission, with every core in C4, holding the NCC lock across
 * the whole sequence; PWR_CFG1 and NCC_CL5_CFG are written from the values
 * read before the CPUCP notify, after it.
 */
static void cl5_enter(void)
{
	uintptr_t ncc = PLAT_NCC_ARCH_BASE;
	uint64_t cfg1, cl5cfg;

	if (!hawi_cl5_ready) {
		return;
	}

	spin_lock(&cl5_lock);
	spin_lock(&ncc_lock);
	mmio_write_32(TEST_CL5_REQS, ++test_cl5_reqs);
	if (hawi_cl5.armed ||
	    (r1_c4_mask != GENMASK_32(PLATFORM_CORE_COUNT - 1U, 0U))) {
		mmio_write_32(TEST_CL5_SKIPS, ++test_cl5_skips);
		spin_unlock(&ncc_lock);
		spin_unlock(&cl5_lock);
		return;
	}
	cfg1 = mmio_read_64(ncc + NCC_PWR_CFG1);
	cl5cfg = mmio_read_64(ncc + NCC_CL5_CFG);
	mmio_setbits_64(ncc + NCC_BOOT_CFG1, NCC_BOOT_CFG1_OK2ENTERCL5);
	(void)cl5_timer_start();
	(void)cpucp_lpm_notify(CPUCP_LPM_STATE_ON, CPUCP_LPM_STATE_CL3);
	mmio_write_64(ncc + NCC_PWR_CFG1, cfg1 | NCC_PWR_CFG1_OK2ENTERCL4 |
		      NCC_PWR_CFG1_OK2ENTERCL3);
	mmio_write_64(ncc + NCC_CL5_CFG, cl5cfg | NCC_CL5_CFG_EN);
	spin_unlock(&ncc_lock);
	hawi_cl5.armed = true;
	spin_unlock(&cl5_lock);
}

/* Downstream BL31 on Hawi v2 silicon, after CL5: set and clear. */
static void udbg_ovr_pulse(void)
{
	mmio_setbits_64(NCC_UDBG_CFG9, NCC_UDBG_CFG9_OVR);
	mmio_write_64(NCC_UDBG_CFG9, mmio_read_64(NCC_UDBG_CFG9) &
		      ~NCC_UDBG_CFG9_OVR);
}

/* The downstream cluster exit; at cold boot without the CPUCP notify. */
static void cl5_exit_regs(bool notify)
{
	uintptr_t ncc = PLAT_NCC_ARCH_BASE;
	uint64_t boot = mmio_read_64(ncc + NCC_BOOT_CFG1);
	uint64_t cfg1 = mmio_read_64(ncc + NCC_PWR_CFG1);
	uint64_t cl5cfg = mmio_read_64(ncc + NCC_CL5_CFG);

	mmio_write_64(ncc + NCC_BOOT_CFG1, (boot & ~NCC_BOOT_CFG1_OK2ENTERCL5) |
		      NCC_BOOT_CFG1_SKIPARCHRESTORE);
	if (hawi_cl5.timer) {
		(void)qti_qtimer_ncc_cl_sleep_timer_cancel(QTI_TID_QTMR_FR3);
		hawi_cl5.timer = false;
	}
	cfg1 = (cfg1 | NCC_PWR_CFG1_OK2SWOFF) & ~NCC_PWR_CFG1_OK2ENTERCL4;
	udbg_ovr_pulse();
	mmio_write_32(NCC_MPAM_S_LLC0_PART_SEL, 0U);
	mmio_write_32(NCC_MPAM_S_LLC3_SLC_SCID, 1U);
	mmio_write_32(NCC_MPAM_NS_LLC0_PART_SEL, 0U);
	mmio_write_32(NCC_MPAM_NS_LLC3_SLC_SCID, 1U);
	cfg1 &= ~NCC_PWR_CFG1_OK2ENTERCL3;
	cl5cfg &= ~NCC_CL5_CFG_EN;
	if (notify) {
		(void)cpucp_lpm_notify(CPUCP_LPM_STATE_CL3, CPUCP_LPM_STATE_ON);
	}
	mmio_write_64(ncc + NCC_PWR_CFG1, cfg1);
	mmio_write_64(ncc + NCC_CL5_CFG, cl5cfg);
}

static void cl5_exit(void)
{
	spin_lock(&cl5_lock);
	if (!hawi_cl5.armed) {
		spin_unlock(&cl5_lock);
		return;
	}
	spin_lock(&ncc_lock);
	test_cl5_exits++;
	if (((mmio_read_32(NCC_MPAM_S_LLC3_SLC_SCID) & 0x3fU) != 1U) ||
	    ((mmio_read_32(NCC_MPAM_NS_LLC3_SLC_SCID) & 0x3fU) != 1U)) {
		test_cl5_lost++;
	}
	mmio_write_32(TEST_CL5_LOST, test_cl5_lost);
	mmio_write_32(TEST_CL5_EXITS, test_cl5_exits);
	cl5_exit_regs(true);
	spin_unlock(&ncc_lock);
	hawi_cl5.armed = false;
	spin_unlock(&cl5_lock);
}

static void r1_dump(const char *when)
{
	uintptr_t ncc = PLAT_NCC_ARCH_BASE;

	NOTICE("R1 %s: shm %x %x %x %x BOOT_CFG1 0x%llx PWR_CFG1 0x%llx CL5_CFG 0x%llx\n",
	       when, mmio_read_32(CPUCP_LPM_SHM),
	       mmio_read_32(CPUCP_LPM_SHM + 4U),
	       mmio_read_32(CPUCP_LPM_SHM + 8U),
	       mmio_read_32(CPUCP_LPM_SHM + 0xcU),
	       (unsigned long long)mmio_read_64(ncc + NCC_BOOT_CFG1),
	       (unsigned long long)mmio_read_64(ncc + NCC_PWR_CFG1),
	       (unsigned long long)mmio_read_64(ncc + NCC_CL5_CFG));
}

/* Cold boot set-up of the cluster LPM sequencer, as the downstream BL31. */
static void cl5_init(void)
{
	unsigned int core;

	r1_dump("boot");
	mmio_write_32(NCC_CL_LPM_CTRL_CL5_TRIG, 1U);
	mmio_write_32(NCC_CL_LPM_CTRL_PWRUP_WAKE, 0U);
	mmio_clrbits_32(APSS_CL5_CFG, APSS_CL5_CFG_CLR);

	mmio_setbits_64(NCC_UDBG_CFG9, NCC_UDBG_CFG9_OVR);
	mmio_write_64(NCC_UDBG_CFG0, mmio_read_64(NCC_UDBG_CFG0) &
		      ~NCC_UDBG_CFG0_CLR);
	mmio_write_64(NCC_UDBG_CFG9, mmio_read_64(NCC_UDBG_CFG9) &
		      ~NCC_UDBG_CFG9_OVR);
	dsbsy();

	if (mmio_read_32(CPUCP_LPM_SHM + CPUCP_LPM_SHM_MAGIC) == CPUCP_LPM_TINI) {
		mmio_write_32(CPUCP_LPM_SHM + CPUCP_LPM_SHM_ACK, CPUCP_LPM_TINI);
	}

	for (core = 0U; core < PLATFORM_CORE_COUNT; core++) {
		hawi_timer_deadline[core] = TIMER_DEADLINE_NONE;
	}

	hawi_cl5_ready = (qti_qtimer_ncc_cl_sleep_timer_init() == 0);

	spin_lock(&ncc_lock);
	cl5_exit_regs(false);
	spin_unlock(&ncc_lock);
	mmio_write_32(TEST_QTIMER_ACR6, 0x3fU);
	mmio_write_32(TEST_CL5_FRAME6_CTL, 0U);
	mmio_write_32(TEST_CL5_LOST, 0U);
	mmio_write_32(TEST_CL5_EXITS, hawi_cl5_ready ? 0U : 0xdeadU);
	mmio_write_32(TEST_CL5_REQS, 0U);
	mmio_write_32(TEST_CL5_SKIPS, 0U);
	dsbsy();
	r1_dump("init");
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
	/* TEST R1: wait for a free channel as the downstream BL31 does. */
	timeout = timeout_init_us(CPUCP_SCMI_TIMEOUT_US);
	while ((mmio_read_32(ch + CPUCP_SCMI_CH_STATUS) !=
		CPUCP_SCMI_CH_STATUS_FREE) && !timeout_elapsed(timeout)) {
	}
	if (mmio_read_32(ch + CPUCP_SCMI_CH_STATUS) !=
	    CPUCP_SCMI_CH_STATUS_FREE) {
		goto out;
	}
	dsbsy();

	mmio_write_32(ch + CPUCP_SCMI_CH_LEN, 4U);
	mmio_write_32(ch + CPUCP_SCMI_CH_HDR, msg | (proto << 10));
	mmio_write_32(ch + CPUCP_SCMI_CH_STATUS, 0U);
	mmio_write_32(ch + CPUCP_SCMI_CH_FLAGS, 0U);
	for (i = 0U; i < words; i++) {
		mmio_write_32(ch + CPUCP_SCMI_CH_PAYLOAD + (i * 4U),
			      payload[i]);
		mmio_write_32(ch + CPUCP_SCMI_CH_LEN, 4U + ((i + 1U) * 4U));
	}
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

	mmio_write_64(cfg, mmio_read_64(cfg) & ~(NCC_PWR_CFG1_LPM_EN &
						 ~BIT_64(16)));
	dsbsy();
}

int plat_qti_pwr_psci_init(uintptr_t warmboot_entry)
{
	hawi_ncc_lpm_off();
	cl5_init();
	ncc_core_c4_allow(false);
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
	ncc_core_c4_allow(false);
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
 * The cluster and system states of the device tree become C4 at their
 * level: the NCC keeps the core context in CL5 too, so to PSCI they are
 * retention states no deeper than the cores below them. The last core into
 * the cluster state arms CL5; the system state adds nothing yet.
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

/* TEST R1: per core, the cluster request and the saved GIC CPU state. */
static bool r1_cl5_req[PLATFORM_CORE_COUNT];
static u_register_t r1_igrpen1[PLATFORM_CORE_COUNT];
static u_register_t r1_pmr[PLATFORM_CORE_COUNT];

void plat_qti_cpu_retention_enter(plat_local_state_t cpu_state)
{
	unsigned int pos = plat_my_core_pos();

	if (cpu_state == QTI_LOCAL_STATE_C4) {
		hawi_timer_deadline[pos] = core_timer_deadline();
		ncc_core_c4_allow(true);
		if (r1_cl5_req[pos]) {
			r1_cl5_req[pos] = false;
			cl5_enter();
		}
		/* Downstream: GIC CPU interface off, redistributor asleep. */
		r1_igrpen1[pos] = read_icc_igrpen1_el3();
		r1_pmr[pos] = read_icc_pmr_el1();
		plat_qti_gic_cpuif_disable();
	}
}

void plat_qti_cpu_retention_exit(plat_local_state_t cpu_state)
{
	unsigned int pos = plat_my_core_pos();

	if (cpu_state == QTI_LOCAL_STATE_C4) {
		plat_qti_gic_cpuif_enable();
		write_icc_igrpen1_el3(r1_igrpen1[pos]);
		write_icc_pmr_el1(r1_pmr[pos]);
		isb();
		udelay(2U);
		ncc_core_c4_allow(false);
		hawi_timer_deadline[pos] = TIMER_DEADLINE_NONE;
		cl5_exit();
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
	hawi_timer_deadline[plat_my_core_pos()] = core_timer_deadline();
	if (states[QTI_PWR_LVL1] == QTI_LOCAL_STATE_C4) {
		r1_cl5_req[plat_my_core_pos()] = true;
	}
}

void plat_qti_pwr_domain_suspend_finish(const uint8_t *states)
{
	/* A core back from a retention state kept its redistributor setup. */
	if (is_local_state_off(states[QTI_PWR_LVL0]) != 0) {
		plat_qti_gic_pcpu_init();
	}
}
