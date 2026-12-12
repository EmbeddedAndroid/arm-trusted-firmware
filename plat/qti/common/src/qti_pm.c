/*
 * Copyright (c) 2018, ARM Limited and Contributors. All rights reserved.
 * Copyright (c) 2018, 2020, The Linux Foundation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <assert.h>

#include <arch_helpers.h>
#include <bl31/bl31.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <drivers/qti/sail_comm/sail_comm.h>
#include <drivers/qti/sec_core/sec_core.h>
#include <drivers/qti/watchdog/watchdog.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <platform.h>
#include <platform_def.h>
#include <qti_cpu.h>
#include <qti_plat.h>

#define QTI_LOCAL_PSTATE_MASK		((1 << QTI_LOCAL_PSTATE_WIDTH) - 1)

/* Last power level of an OS-initiated request, State ID bits [27:24]. */
#define QTI_LAST_MAN_LEVEL_SHIFT	24
#define QTI_LAST_MAN_LEVEL_MASK		(QTI_LOCAL_PSTATE_MASK <<	\
					 QTI_LAST_MAN_LEVEL_SHIFT)

/* The local power state of power level lvl in an idle State ID. */
static plat_local_state_t qti_local_state(unsigned int state_id,
					  unsigned int lvl)
{
	const qti_pstate_field_t *fields = plat_qti_pstate_fields();
	unsigned int shift = lvl * QTI_LOCAL_PSTATE_WIDTH;
	unsigned int width = QTI_LOCAL_PSTATE_WIDTH;
	unsigned int id;
	size_t i;

	if (fields != NULL) {
		shift = fields[lvl].shift;
		width = fields[lvl].width;
	}

	assert((shift + width) <= QTI_LAST_MAN_LEVEL_SHIFT);
	id = (state_id >> shift) & ((1U << width) - 1U);

	for (i = 0U; (fields != NULL) && (i < fields[lvl].num_map); i++) {
		if (fields[lvl].map[i].id == id) {
			return fields[lvl].map[i].state;
		}
	}

	return id;
}

/*******************************************************************************
 * QTI standard platform handler called to check the validity of the power
 * state parameter. The power state parameter has to be a composite power
 * state.
 ******************************************************************************/
int qti_validate_power_state(unsigned int power_state,
			     psci_power_state_t *req_state)
{
	unsigned int state_id;
	int i;
	const unsigned int *idle_states = plat_qti_pm_idle_states();

	assert(req_state);

#if PSCI_OS_INIT_MODE
	req_state->last_at_pwrlvl = (power_state & QTI_LAST_MAN_LEVEL_MASK) >>
				    QTI_LAST_MAN_LEVEL_SHIFT;
	if (req_state->last_at_pwrlvl > PLAT_MAX_PWR_LVL) {
		return PSCI_E_INVALID_PARAMS;
	}
	power_state &= ~QTI_LAST_MAN_LEVEL_MASK;
#endif

	/*
	 *  Currently we are using a linear search for finding the matching
	 *  entry in the idle power state array. This can be made a binary
	 *  search if the number of entries justify the additional complexity.
	 */
	for (i = 0; !!idle_states[i]; i++) {
		if (power_state == idle_states[i])
			break;
	}

	/* Return error if entry not found in the idle state array */
	if (!idle_states[i])
		return PSCI_E_INVALID_PARAMS;

	i = 0;
	state_id = psci_get_pstate_id(power_state);

	/* Parse the State ID and populate the state info parameter */
	for (i = QTI_PWR_LVL0; i <= PLAT_MAX_PWR_LVL; i++) {
		req_state->pwr_domain_state[i] = qti_local_state(state_id, i);
	}

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * PLATFORM FUNCTIONS
 ******************************************************************************/

/**
 * CPU power on function - ideally we want a wrapper since this function is
 * target specific. But to unblock teams.
 */
static int qti_cpu_power_on(u_register_t mpidr)
{
	int core_pos = plat_core_pos_by_mpidr(mpidr);

	/* If not valid mpidr, return error */
	if (core_pos < 0 || core_pos >= PLATFORM_CORE_COUNT) {
		return PSCI_E_INVALID_PARAMS;
	}

	return plat_qti_pwr_domain_on(mpidr, core_pos);
}

static bool is_cpu_off(const psci_power_state_t *target_state)
{
	if ((target_state->pwr_domain_state[QTI_PWR_LVL0] ==
	     QTI_LOCAL_STATE_OFF) ||
	    (target_state->pwr_domain_state[QTI_PWR_LVL0] ==
	     QTI_LOCAL_STATE_DEEPOFF)) {
		return true;
	} else {
		return false;
	}
}

static void qti_cpu_power_on_finish(const psci_power_state_t *target_state)
{
	const uint8_t *pwr_states =
	    (const uint8_t *)target_state->pwr_domain_state;

	plat_qti_pwr_domain_on_finish(plat_my_core_pos(), pwr_states);

	if (is_cpu_off(target_state)) {
		plat_qti_gic_cpuif_enable();
		qti_watchdog_set_target(QTI_WATCHDOG_CPU_WAKEUP);
	}
}

/*
 * Route non-secure interrupts to EL3 so that they end a retention WFI, and
 * return the SCR_EL3 value that hands them back to the non-secure world.
 * Route both IRQ and FIQ: GICv3 delivers NS Group 1 interrupts as FIQ, GICv2
 * as IRQ.
 */
static u_register_t qti_route_ns_irqs_to_el3(void)
{
	u_register_t scr = read_scr_el3();

	write_scr_el3(scr | SCR_IRQ_BIT | SCR_FIQ_BIT);
	isb();

	return scr;
}

static void qti_cpu_standby(plat_local_state_t cpu_state)
{
	u_register_t scr;

	assert((cpu_state >= QTI_LOCAL_STATE_STB) &&
	       (cpu_state <= PLAT_MAX_RET_STATE));

	plat_qti_cpu_retention_enter(cpu_state);
	scr = qti_route_ns_irqs_to_el3();

	dsb();
	wfi();

	write_scr_el3(scr);
	isb();
	plat_qti_cpu_retention_exit(cpu_state);
}

static void qti_node_power_off(const psci_power_state_t *target_state)
{
	plat_qti_pwr_domain_off((const uint8_t *)target_state->pwr_domain_state);
	if (is_cpu_off(target_state)) {
		/* Move the bark interrupt before this CPU can no longer service it. */
		qti_watchdog_set_target(QTI_WATCHDOG_CPU_HOTPLUG);
		plat_qti_gic_cpuif_disable();
	}
}

/* SCR_EL3 of each core in a retention state above the core level. */
static u_register_t qti_retention_scr[PLATFORM_CORE_COUNT];

static void qti_node_suspend(const psci_power_state_t *target_state)
{
	/* plat_qti_cpu_park() would wait for a CPU_ON that never comes. */
	if ((PLAT_QTI_CPU_PARK != 0) && is_cpu_off(target_state)) {
		ERROR("PSCI: power-down suspend with CPU_OFF parking\n");
		panic();
	}
	plat_qti_pwr_domain_suspend((const uint8_t *)target_state->pwr_domain_state);
	if (is_cpu_off(target_state)) {
		/* Move the bark interrupt before this CPU disables its GIC interface. */
		qti_watchdog_set_target(QTI_WATCHDOG_CPU_SUSPEND);
		plat_qti_gic_cpuif_disable();
		return;
	}

	/* PSCI ends a retention state above the core level with a plain WFI. */
	plat_qti_cpu_retention_enter(target_state->pwr_domain_state[QTI_PWR_LVL0]);
	qti_retention_scr[plat_my_core_pos()] = qti_route_ns_irqs_to_el3();
}

static void qti_node_suspend_finish(const psci_power_state_t *target_state)
{
	const uint8_t *pwr_states =
	    (const uint8_t *)target_state->pwr_domain_state;

	if (!is_cpu_off(target_state)) {
		write_scr_el3(qti_retention_scr[plat_my_core_pos()]);
		isb();
		plat_qti_cpu_retention_exit(pwr_states[QTI_PWR_LVL0]);
	}
	plat_qti_pwr_domain_suspend_finish(pwr_states);
	if (is_cpu_off(target_state)) {
		plat_qti_gic_cpuif_enable();
		qti_watchdog_set_target(QTI_WATCHDOG_CPU_WAKEUP);
	}
}

static __dead2 void assert_ps_hold(void)
{
#ifdef QTI_PS_HOLD_REG
	mmio_write_32(QTI_PS_HOLD_REG, 0);
	mdelay(1000);
#endif

	/* Should be dead before reaching this. */
	panic();
}

__dead2 void qti_system_off(void)
{
	qti_pmic_prepare_shutdown();
	qti_sail_notify_shutdown();
	assert_ps_hold();
}

__dead2 void qti_system_reset(void)
{
	qti_pmic_prepare_reset();
	qti_sail_notify_reset();
	assert_ps_hold();
}

void qti_get_sys_suspend_power_state(psci_power_state_t *req_state)
{
	int i;
	unsigned int state_id, power_state;
	const unsigned int *idle_states = plat_qti_pm_idle_states();

	for (i = 0; i <= PLAT_MAX_PWR_LVL; i++) {
		req_state->pwr_domain_state[i] = PSCI_LOCAL_STATE_RUN;
	}

	/*
	 * Find deepest state.
	 * The idle-states array is 0-terminated, so the deepest state is the
	 * last non-zero element, i.e. the one immediately before the terminator.
	 */
	i = 0;
	while (idle_states[i] != 0U) {
		i++;
	}

	/* Need at least one valid state before the terminator. */
	assert(i > 0);
	power_state = idle_states[i - 1];
	state_id = psci_get_pstate_id(power_state);

	/* Parse the State ID and populate the state info parameter */
	for (i = QTI_PWR_LVL0; i <= PLAT_MAX_PWR_LVL; i++) {
		req_state->pwr_domain_state[i] = qti_local_state(state_id, i);
	}

#if PSCI_OS_INIT_MODE
	req_state->last_at_pwrlvl = PLAT_MAX_PWR_LVL;
#endif
}

/*
 * psci_system_suspend() denies a request whose state does not power down the
 * system level, so SYSTEM_SUSPEND is only worth advertising when the deepest
 * idle state of the backend reaches it.
 */
static bool qti_sys_suspend_supported(void)
{
	psci_power_state_t state;

	qti_get_sys_suspend_power_state(&state);

	return state.pwr_domain_state[PLAT_MAX_PWR_LVL] > PLAT_MAX_RET_STATE;
}

/*
 * Structure containing platform specific PSCI operations. Common
 * PSCI layer will use this.
 */
static plat_psci_ops_t plat_qti_psci_pm_ops = {
	.pwr_domain_on = qti_cpu_power_on,
	.pwr_domain_on_finish = qti_cpu_power_on_finish,
	.cpu_standby = qti_cpu_standby,
	.pwr_domain_off = qti_node_power_off,
#if PLAT_QTI_CPU_PARK
	.pwr_domain_pwr_down = plat_qti_cpu_park,
#endif
	.pwr_domain_suspend = qti_node_suspend,
	.pwr_domain_suspend_finish = qti_node_suspend_finish,
	.system_off = qti_system_off,
	.system_reset = qti_system_reset,
	.get_node_hw_state = NULL,
	.translate_power_state_by_mpidr = NULL,
	.validate_power_state = qti_validate_power_state,
};

/**
 * The QTI Standard platform definition of platform porting API
 * `plat_setup_psci_ops`.
 */
int plat_setup_psci_ops(uintptr_t sec_entrypoint,
			const plat_psci_ops_t **psci_ops)
{
	int err;

	qti_sec_core_remap((uintptr_t)bl31_warm_entrypoint);

	err = plat_qti_pwr_psci_init((uintptr_t)bl31_warm_entrypoint);
	if (err != PSCI_E_SUCCESS) {
		return err;
	}

	if (qti_sys_suspend_supported()) {
		plat_qti_psci_pm_ops.get_sys_suspend_power_state =
			qti_get_sys_suspend_power_state;
	}

	*psci_ops = &plat_qti_psci_pm_ops;

	return err;
}
