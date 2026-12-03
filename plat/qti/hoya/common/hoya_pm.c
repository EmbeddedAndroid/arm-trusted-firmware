/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stddef.h>
#include <stdint.h>

#include <arch_helpers.h>
#include <common/debug.h>
#include <cpucp.h>
#include <drivers/delay_timer.h>
#include <drivers/qti/pcu/pcu.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <lib/spinlock.h>
#include <lib/utils_def.h>
#include <plat/common/platform.h>

#include <platform_def.h>
#include <qti_plat.h>

/*
 * Native (hoya/lemans) backend for the QTI PSCI power-domain hooks declared in
 * qti_plat.h. The secondary-core cold-boot bringup and reset-vector setup are
 * performed natively via the raw APSS IPM register sequence below. CPU_OFF
 * collapses the core through its IPM sequencer where the chipset provides the
 * sequence. Chipsets with the PCU driver also power down cores and clusters
 * in CPU_SUSPEND, down to the apps RSC sleep sequence; the others idle in WFI.
 */

/* Per-core APSS IPM register block. */
#define APSS_CPU_IPM_REG_BASE			0x18000000U
#define APSS_CPU_IPM_REG_OFFSET			0x10000U
#define APSS_CPU_IPM_REG(core)			(APSS_CPU_IPM_REG_BASE + \
						 ((core) * APSS_CPU_IPM_REG_OFFSET))

#define CPU_HEAD_SWITCH_CTL(core)		(APSS_CPU_IPM_REG(core) + 0x08U)
#define CPU_SEQ_FORCE_PWR_CTL_EN(core)		(APSS_CPU_IPM_REG(core) + 0x1cU)
#define CPU_SEQ_FORCE_PWR_CTL_VAL(core)		(APSS_CPU_IPM_REG(core) + 0x20U)
#define CPU_SEQ_CTL(core)			(APSS_CPU_IPM_REG(core) + 0x24U)
#define CPU_PCHANNEL_FSM_CTL(core)		(APSS_CPU_IPM_REG(core) + 0x44U)
#define CPU_PCHANNEL_CTLER_STATUS(core)		(APSS_CPU_IPM_REG(core) + 0x4cU)

#define CPU_SEQ_CTL_RESET			0x400U
#define CPU_SEQ_CTL_EN				BIT_32(0)
#define CPU_SEQ_CTL_PWR_STATE_IDX(idx)		((idx) << 8)
#define CPU_SEQ_CTL_START_ADDR(cmd)		((cmd) << 16)
#define PCHANNEL_MASK_WAKEUP			BIT_32(13)
#define CTLER_STATUS_LPM_ENTER_COND		BIT_32(12)

#define CPU_OFF_TIMEOUT_US			10000U

/* Sequencer instruction memory, four 8-bit commands per word. */
#define APSS_SEQ_COMMON_INSTR(n)		(0x180c0000U + ((n) * 4U))

static const uint32_t cpu_off_seq[] = QTI_CPU_OFF_SEQ;
static const uint32_t gold_cpu_off_seq[] = QTI_GOLD_CPU_OFF_SEQ;

static void cpu_off_seq_load(const uint32_t *seq, size_t len, uint32_t start)
{
	for (size_t i = 0U; i < len; i++) {
		mmio_write_32(APSS_SEQ_COMMON_INSTR(start / 4U + i), seq[i]);
	}
}

#ifdef QTI_PCU_ENABLED
#define HAS_CPU_SEQ				true
#else
#define HAS_CPU_SEQ				(ARRAY_SIZE(cpu_off_seq) != 0U)
#endif

/* Arm the core sequencer for @state on the next power-down; 0 disarms it. */
static void cpu_seq_set(unsigned int core, unsigned int state)
{
#ifdef QTI_PCU_ENABLED
	qti_pcu_cpu_lpm(core, state);
#else
	uint32_t start = QTI_CPU_OFF_SEQ_START;
	uint32_t val = CPU_SEQ_CTL_RESET;

	if ((ARRAY_SIZE(gold_cpu_off_seq) != 0U) &&
	    (core >= QTI_FIRST_GOLD_CORE)) {
		start = QTI_GOLD_CPU_OFF_SEQ_START;
	}
	if (state != 0U) {
		val = CPU_SEQ_CTL_START_ADDR(start) |
		      CPU_SEQ_CTL_PWR_STATE_IDX(state) | CPU_SEQ_CTL_EN;
	}
	mmio_write_32(CPU_SEQ_CTL(core), val);
#endif
}

#ifdef QTI_PCU_ENABLED
/*
 * Cores that have been powered on. The raw power-on of a core that never was
 * cannot wake its cluster from power-down, so a cluster keeps its L3 up, and
 * the system stays out of RSC sleep, until all of their cores have been on.
 */
static bool core_was_on[PLATFORM_CORE_COUNT];

static bool cores_were_on(unsigned int first, unsigned int count)
{
	for (unsigned int i = first; i < first + count; i++) {
		if (!core_was_on[i]) {
			return false;
		}
	}

	return true;
}

static void cluster_lpm_set(const uint8_t *states)
{
	unsigned int cluster = plat_qti_my_cluster_pos();

	if ((states[QTI_PWR_LVL1] > PLAT_MAX_RET_STATE) &&
	    cores_were_on(cluster * PLAT_CLUSTER0_CORE_COUNT,
			  PLAT_CLUSTER0_CORE_COUNT)) {
		qti_pcu_cluster_lpm(cluster, states[QTI_PWR_LVL1]);
	}
}
#endif

/*
 * APSS cluster (L3/DSU) IPM alias register block (APSS_ALIAS_1). Used for the
 * L3 sequences of a separate gold DSU.
 */
#define APSS_CL_IPM_REG_BASE			0x18090000U

#define L3_SEQ_FORCE_PWR_CTL_EN			(APSS_CL_IPM_REG_BASE + 0x1cU)
#define L3_SEQ_FORCE_PWR_CTL_VAL		(APSS_CL_IPM_REG_BASE + 0x20U)
#define L3_SEQ_STS1				(APSS_CL_IPM_REG_BASE + 0x38U)
#define CL_PCHANNEL_FSM_CTL			(APSS_CL_IPM_REG_BASE + 0x44U)

#define L3_SEQ_STS1_MEM_REPAIR_DONE		0x40000U
#define L3_SEQ_FORCE_PWR_CTL_MEM_REPAIR		0x2000000U

/*
 * IPM sequencer that repairs the memories of the gold cores on the gold rail:
 * force power control enable and value registers, and a status register.
 */
#define CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_EN	(QTI_APC1_MEM_REPAIR_SEQ)
#define CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_VAL	(QTI_APC1_MEM_REPAIR_SEQ + 0x4U)
#define CPU_MEM_REPAIR_SEQ_STS1			(QTI_APC1_MEM_REPAIR_SEQ + 0x10U)

/* Upper bound for the memory-repair "done" handshake. */
#define MEM_REPAIR_TIMEOUT_US			10000U

/*
 * Gold-cluster (APC1) SAW4 AVS rail. The SAW4 instance for the gold rail is
 * at 0x18101000, with the AVS register region at +0x800 and the status
 * region at +0xc00.
 */
#define GOLD_SAW4_BASE				0x18101000U
#define GOLD_SAW4_VCTL				(GOLD_SAW4_BASE + 0x900U)
#define GOLD_SAW4_AVS_CTL			(GOLD_SAW4_BASE + 0x904U)
#define GOLD_SAW4_PMIC_STS			(GOLD_SAW4_BASE + 0xc18U)

#define SAW4_AVS_CTL_EN				0x1U
#define SAW4_AVS_CTL_CTL_SEL			0x10U

#define SAW4_PMIC_STS_STATE_MASK		0x30000U
#define SAW4_PMIC_STS_CURR_DATA_MASK		0xffffU

/*
 * SAW4_VCTL encodes SIZE[20], ADR_IDX[18:16] and PMIC_DATA[15:0]. The enable
 * write uses the 8-bit EN address index (3) with data 0x80; the voltage write
 * uses the 16-bit VCTL address index (0) with the boot voltage as data.
 */
#define SAW4_VCTL_ENABLE			0x30080U
#define SAW4_VCTL_SET_VOLTAGE			(0x100000U | QTI_GOLD_RAIL_BOOT_MV)

#define SAW4_PMIC_WRITE_RETRY			200U

/*
 * State of the one-time gold domain bring-up, also reported by each of its
 * steps; a domain that failed is not retried.
 */
enum gold_domain_state {
	GOLD_DOMAIN_OFF,
	GOLD_DOMAIN_ON,
	GOLD_DOMAIN_FAIL,
};

/*
 * Repair the L3 memories of the gold cluster. Performed once, before the first
 * gold core is powered on.
 */
static enum gold_domain_state l3_memory_repair(void)
{
	uint32_t val;
	uint64_t timeout;

	val = mmio_read_32(L3_SEQ_FORCE_PWR_CTL_VAL);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL,
		      val | L3_SEQ_FORCE_PWR_CTL_MEM_REPAIR);

	val = mmio_read_32(L3_SEQ_FORCE_PWR_CTL_EN);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_EN,
		      val | L3_SEQ_FORCE_PWR_CTL_MEM_REPAIR);

	timeout = timeout_init_us(MEM_REPAIR_TIMEOUT_US);
	while ((mmio_read_32(L3_SEQ_STS1) & L3_SEQ_STS1_MEM_REPAIR_DONE) == 0U) {
		if (timeout_elapsed(timeout)) {
			ERROR("L3 memory repair timed out\n");
			return GOLD_DOMAIN_FAIL;
		}
	}

	val = mmio_read_32(L3_SEQ_FORCE_PWR_CTL_VAL);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL,
		      val & ~L3_SEQ_FORCE_PWR_CTL_MEM_REPAIR);

	val = mmio_read_32(L3_SEQ_FORCE_PWR_CTL_EN);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_EN,
		      val & ~L3_SEQ_FORCE_PWR_CTL_MEM_REPAIR);

	return GOLD_DOMAIN_ON;
}

/* Execute the gold-cluster L3 turn-on sequence. Performed once. */
static void l3_cold_boot(void)
{
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_EN, 0x0U);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x010801a2U);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x01080082U);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x0108008aU);
	udelay(20);

	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x0108008eU);
	udelay(20);

	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x0108009eU);
	udelay(4);

	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x0108008eU);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x0108008cU);
	udelay(4);

	mmio_write_32(CL_PCHANNEL_FSM_CTL, 0x2000001U);
	mmio_write_32(L3_SEQ_FORCE_PWR_CTL_VAL, 0x8004cU);
	mmio_write_32(CL_PCHANNEL_FSM_CTL, 0x2000000U);
}

/*
 * Repair the memories of the gold cores. Performed once, after the gold rail
 * is up and before the first gold core is powered on.
 */
static enum gold_domain_state cpu_memory_repair(void)
{
	uint32_t val;
	uint64_t timeout;

	val = mmio_read_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_EN);
	mmio_write_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_EN,
		      val | QTI_APC1_MEM_REPAIR_REQ);

	val = mmio_read_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_VAL);
	mmio_write_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_VAL,
		      val | QTI_APC1_MEM_REPAIR_REQ);

	timeout = timeout_init_us(MEM_REPAIR_TIMEOUT_US);
	while ((mmio_read_32(CPU_MEM_REPAIR_SEQ_STS1) &
		QTI_APC1_MEM_REPAIR_DONE) == 0U) {
		if (timeout_elapsed(timeout)) {
			ERROR("Memory repair of sequencer 0x%lx timed out\n",
			      (unsigned long)QTI_APC1_MEM_REPAIR_SEQ);
			return GOLD_DOMAIN_FAIL;
		}
	}

	val = mmio_read_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_VAL);
	mmio_write_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_VAL,
		      val & ~QTI_APC1_MEM_REPAIR_REQ);

	val = mmio_read_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_EN);
	mmio_write_32(CPU_MEM_REPAIR_SEQ_FORCE_PWR_CTL_EN,
		      val & ~QTI_APC1_MEM_REPAIR_REQ);

	return GOLD_DOMAIN_ON;
}

/*
 * Wait for the gold-cluster SAW4 PMIC write to complete. Returns true when the
 * PMIC is idle (and, if requested, matches @expect_data), false on timeout.
 */
static bool saw4_pmic_wait(uint32_t expect_data, bool check_data)
{
	unsigned int retry = SAW4_PMIC_WRITE_RETRY;

	while (retry-- > 0U) {
		uint32_t sts = mmio_read_32(GOLD_SAW4_PMIC_STS);

		if (((sts & SAW4_PMIC_STS_STATE_MASK) == 0U) &&
		    (!check_data ||
		     ((sts & SAW4_PMIC_STS_CURR_DATA_MASK) == expect_data))) {
			return true;
		}

		udelay(2);
	}

	return false;
}

/*
 * Enable the gold-cluster (APC1) SAW4 AVS rail and drive it to its boot
 * voltage; without it the gold cluster has no supply and its cores never
 * come out of reset.
 */
static enum gold_domain_state set_gold_cluster_voltage(void)
{
	uint32_t val;

	/* Let the SAW hardware adjust the rail voltage. */
	val = mmio_read_32(GOLD_SAW4_AVS_CTL);
	mmio_write_32(GOLD_SAW4_AVS_CTL, val | SAW4_AVS_CTL_EN);

	val = mmio_read_32(GOLD_SAW4_AVS_CTL);
	mmio_write_32(GOLD_SAW4_AVS_CTL, val | SAW4_AVS_CTL_CTL_SEL);

	/* Enable the PMIC rail and wait for warm-up. */
	mmio_write_32(GOLD_SAW4_VCTL, SAW4_VCTL_ENABLE);
	if (!saw4_pmic_wait(0U, false)) {
		ERROR("gold SAW4 PMIC enable timed out\n");
		return GOLD_DOMAIN_FAIL;
	}
	udelay(90);

	/* Restore the rail to its boot voltage. */
	mmio_write_32(GOLD_SAW4_VCTL, SAW4_VCTL_SET_VOLTAGE);
	if (!saw4_pmic_wait(QTI_GOLD_RAIL_BOOT_MV, true)) {
		ERROR("gold SAW4 PMIC voltage set timed out\n");
		return GOLD_DOMAIN_FAIL;
	}

	return GOLD_DOMAIN_ON;
}

/*
 * Gold domain bring-up: the gold rail, the L3 of the gold DSU where it is a
 * separate one, then the memories of the gold cores where a sequencer
 * repairs them.
 */
static enum gold_domain_state gold_domain_bring_up(void)
{
	if (set_gold_cluster_voltage() != GOLD_DOMAIN_ON) {
		return GOLD_DOMAIN_FAIL;
	}

	if (QTI_GOLD_HAS_SEPARATE_DSU != 0) {
		if (l3_memory_repair() != GOLD_DOMAIN_ON) {
			return GOLD_DOMAIN_FAIL;
		}
		l3_cold_boot();
	}

	if ((QTI_APC1_MEM_REPAIR_SEQ != 0U) &&
	    (cpu_memory_repair() != GOLD_DOMAIN_ON)) {
		return GOLD_DOMAIN_FAIL;
	}

	return GOLD_DOMAIN_ON;
}

/* One-time gold domain bring-up, run before its first core powers on. */
static enum gold_domain_state gold_domain_cold_boot(void)
{
	static spinlock_t gold_domain_lock;
	static enum gold_domain_state gold_domain;
	enum gold_domain_state ret;

	spin_lock(&gold_domain_lock);
	if (gold_domain == GOLD_DOMAIN_OFF) {
		gold_domain = gold_domain_bring_up();
	}
	ret = gold_domain;
	spin_unlock(&gold_domain_lock);

	return ret;
}

/* plat_qti_pwr_psci_init - PSCI backend init hook. */
int plat_qti_pwr_psci_init(uintptr_t warmboot_entry)
{
	(void)warmboot_entry;

#ifdef QTI_PCU_ENABLED
	qti_pcu_init();
	core_was_on[plat_my_core_pos()] = true;
#endif
	cpu_off_seq_load(cpu_off_seq, ARRAY_SIZE(cpu_off_seq),
			 QTI_CPU_OFF_SEQ_START);
	cpu_off_seq_load(gold_cpu_off_seq, ARRAY_SIZE(gold_cpu_off_seq),
			 QTI_GOLD_CPU_OFF_SEQ_START);

	return PSCI_E_SUCCESS;
}

/*
 * Wake a core its sequencer collapsed at CPU_OFF: the sequence powers it up
 * on the wake event. CPU_ON can arrive before the core has reached its last
 * WFI, so wait for the collapse first.
 */
static int cpu_wake(u_register_t mpidr, int core_pos)
{
	uint64_t timeout = timeout_init_us(CPU_OFF_TIMEOUT_US);

	while ((mmio_read_32(CPU_PCHANNEL_CTLER_STATUS(core_pos)) &
		CTLER_STATUS_LPM_ENTER_COND) == 0U) {
		if (timeout_elapsed(timeout)) {
			ERROR("CPU%d did not power down\n", core_pos);
			return PSCI_E_INTERN_FAIL;
		}
	}

	plat_ic_raise_el3_sgi(PLAT_INT_ID_CPU_WAKEUP_SGI, mpidr);
	mmio_clrbits_32(CPU_PCHANNEL_FSM_CTL(core_pos), PCHANNEL_MASK_WAKEUP);

	return PSCI_E_SUCCESS;
}

/*
 * plat_qti_pwr_domain_on - power on a secondary core using the raw APSS IPM
 * reset sequence.
 */
int plat_qti_pwr_domain_on(u_register_t mpidr, int core_pos)
{
	if (HAS_CPU_SEQ &&
	    ((mmio_read_32(CPU_SEQ_CTL(core_pos)) & CPU_SEQ_CTL_EN) != 0U)) {
		return cpu_wake(mpidr, core_pos);
	}

	/* Bring up the gold domain before powering on its first core. */
	if ((core_pos >= QTI_FIRST_GOLD_CORE) &&
	    (gold_domain_cold_boot() != GOLD_DOMAIN_ON)) {
		return PSCI_E_INTERN_FAIL;
	}

	/* Program skew between en_few and en_rest. */
	mmio_write_32(CPU_HEAD_SWITCH_CTL(core_pos), 0x28U);

	/* Clear power-control enables. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_EN(core_pos), 0x0U);

	/* Close the core logic head switch. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x642U);
	udelay(2);

	/* Deassert core memory and logic clamp. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x402U);

	/* Deassert core memory slp_nret_n and slp_ret_n. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x40aU);
	udelay(4);
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x40eU);
	udelay(4);

	/* Assert and deassert wl_en_clk. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x50eU);
	udelay(2);
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x40eU);

	/* Deassert clock off. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x40cU);
	udelay(2);

	/* Assert the core P-channel power-up request. */
	mmio_write_32(CPU_PCHANNEL_FSM_CTL(core_pos), 0x1U);

	/* Deassert core reset. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x43cU);

	/* Deassert the core P-channel power-up request. */
	mmio_write_32(CPU_PCHANNEL_FSM_CTL(core_pos), 0x0U);

	/* Assert OSM core active. */
	mmio_write_32(CPU_SEQ_FORCE_PWR_CTL_VAL(core_pos), 0x443cU);

	/* Assert CPU_PWRDUP. */
	mmio_write_32(CPU_HEAD_SWITCH_CTL(core_pos), 0x428U);

	return PSCI_E_SUCCESS;
}

/*
 * plat_qti_pwr_domain_on_finish - per-core setup once it has come online.
 *
 * Request CPUCP to enable the core's clock domain and disable the
 * sequencers armed at CPU_OFF. The GIC redistributor for the core is
 * initialised by the generic GIC driver via gic_pcpu_init().
 */
void plat_qti_pwr_domain_on_finish(int core_pos, const uint8_t *states)
{
	cpucp_clkdom_init();

#ifdef QTI_PCU_ENABLED
	if (states[QTI_PWR_LVL1] > PLAT_MAX_RET_STATE) {
		qti_pcu_cluster_lpm(plat_qti_my_cluster_pos(), 0U);
	}
	core_was_on[core_pos] = true;
#else
	(void)states;
#endif

	if (HAS_CPU_SEQ) {
		cpu_seq_set(core_pos, 0U);
	}
}

/*
 * Have the core sequencer collapse the core on the power-down request it
 * raises at its last WFI, with wake-ups masked so that an interrupt cannot
 * cut the collapse short. CPU_ON then powers it up again from off. The last
 * core of a cluster also takes the cluster down, once all its cores have
 * been on.
 */
void plat_qti_pwr_domain_off(const uint8_t *states)
{
	unsigned int core;

	if (!HAS_CPU_SEQ) {
		return;
	}

	core = plat_my_core_pos();
	cpu_seq_set(core, QTI_LOCAL_STATE_DEEPOFF);
#ifdef QTI_PCU_ENABLED
	cluster_lpm_set(states);
#else
	(void)states;
#endif
	mmio_setbits_32(CPU_PCHANNEL_FSM_CTL(core), PCHANNEL_MASK_WAKEUP);
}

/*
 * A core suspended to a power-down state is collapsed by its sequencer on the
 * power-down request of its last WFI and powered up on its wake-up event,
 * back through the warm boot entry. The last core of a cluster also arms the
 * L3 sequencer, and the last core of the system selects the apps RSC sleep
 * sequence, once all the cores under them have been on. The PDC stays up.
 *
 * The GIC CPU interface is off and the core marked asleep before that WFI,
 * so a wake-up interrupt reaches the sequencer, not the core, and the WFI
 * does not return on one. A WFI that returns anyway (a debug halt) panics in
 * PSCI: these cores cannot abandon a power-down.
 */
void plat_qti_pwr_domain_suspend(const uint8_t *states)
{
	unsigned int core = plat_my_core_pos();

	if (states[QTI_PWR_LVL0] <= PLAT_MAX_RET_STATE) {
		return;
	}

	cpu_seq_set(core, states[QTI_PWR_LVL0]);
#ifdef QTI_PCU_ENABLED
	cluster_lpm_set(states);

	if ((states[QTI_PWR_LVL2] != QTI_LOCAL_STATE_RUN) &&
	    cores_were_on(0U, PLATFORM_CORE_COUNT)) {
		qti_pcu_rsc_lpm(QTI_PCU_RSC_SLEEP);
	}
#endif
}

void plat_qti_pwr_domain_suspend_finish(const uint8_t *states)
{
	unsigned int core = plat_my_core_pos();

	if (states[QTI_PWR_LVL0] <= PLAT_MAX_RET_STATE) {
		return;
	}

#ifdef QTI_PCU_ENABLED
	if (states[QTI_PWR_LVL2] != QTI_LOCAL_STATE_RUN) {
		qti_pcu_rsc_lpm(QTI_PCU_RSC_IDLE);
	}

	if (states[QTI_PWR_LVL1] > PLAT_MAX_RET_STATE) {
		qti_pcu_cluster_lpm(plat_qti_my_cluster_pos(), 0U);
	}
#endif

	cpu_seq_set(core, 0U);
}

/*
 * No native EL3 handler exists for QTI-specific interrupts. The CPU wake-up
 * SGI that woke a core is expected here; drop it.
 */
void plat_qti_invoke_unhandled_isr(uint32_t id, void *handle)
{
	(void)id;
	(void)handle;
}

/*
 * plat_qti_pm_idle_states - advertise the supported CPU idle states.
 *
 * CPU-level standby is a WFI handled by qti_cpu_standby(). With the PCU
 * driver the core, cluster and apps RSC level power-down states follow.
 * None powers down PLAT_MAX_PWR_LVL, so SYSTEM_SUSPEND is not offered.
 */
const unsigned int *plat_qti_pm_idle_states(void)
{
	static const unsigned int idle_states[] = {
		qti_make_pwrstate_lvl0(QTI_LOCAL_STATE_STB,
				       PSTATE_TYPE_STANDBY),
#ifdef QTI_PCU_ENABLED
		qti_make_pwrstate_lvl0(QTI_LOCAL_STATE_OFF,
				       PSTATE_TYPE_POWERDOWN),
		qti_make_pwrstate_lvl0(QTI_LOCAL_STATE_DEEPOFF,
				       PSTATE_TYPE_POWERDOWN),
		qti_make_pwrstate_lvl1(QTI_LOCAL_STATE_DEEPOFF,
				       QTI_LOCAL_STATE_DEEPOFF,
				       PSTATE_TYPE_POWERDOWN),
		qti_make_pwrstate_lvl2(QTI_LOCAL_STATE_STB,
				       QTI_LOCAL_STATE_DEEPOFF,
				       QTI_LOCAL_STATE_DEEPOFF,
				       PSTATE_TYPE_POWERDOWN),
#endif
		0,
	};

	return idle_states;
}
