/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <common/debug.h>
#include <cpu_config.h>
#include <cpucp.h>
#include <cpucp_hwio.h>
#include <drivers/arm/css/scmi.h>
#include <drivers/delay_timer.h>
#include <lib/mmio.h>
#include <lib/spinlock.h>
#include <plat/common/platform.h>

#include <scmi_private.h>

/*
 * Lean CPUCP host driver for TF-A. Only the clock-domain enable path that is
 * required during secondary-core cold boot is implemented. CPUCP speaks the
 * SCMI protocol over a shared-memory mailbox, so the generic TF-A SCMI driver
 * (drivers/arm/css/scmi) is reused for the transport and message handling; this
 * file only wires up the CPUCP mailbox/doorbell and issues the SCMI Clock
 * Management "config set" command that is not part of the generic driver.
 */

/* SCMI Clock Management protocol (SCMI spec, Section 4.6). */
#define SCMI_CLOCK_PROTO_ID			0x14
#define SCMI_CLOCK_CONFIG_SET_MSG		0x7

/* Message length: header word (4) + clock_id (4) + attributes (4). */
#define SCMI_CLOCK_CONFIG_SET_MSG_LEN		12

/* CLOCK_CONFIG_SET attributes: enable the clock. */
#define SCMI_CLOCK_CONFIG_SET_ENABLE		0x1

/* CPUCP doorbell: APSS -> CPUCP IPC interrupt trigger bit. */
#define CPUCP_DB_MODIFY_MASK		\
	(1U << APSS_SHARED_TZ_IPC_INTERRUPT_OSM_IPC_SHFT)
#define CPUCP_DB_PRESERVE_MASK		(~CPUCP_DB_MODIFY_MASK)

/* CPUCP SCMI channel poll interval and command timeout, in micro-seconds. */
#define CPUCP_SCMI_POLL_DELAY_US		1U
#define CPUCP_SCMI_TIMEOUT_US			(500U * 1000U)

/* Time CPUCP takes to bring a clock domain up after it answers, in us. */
#define CPUCP_CLKDOM_UP_TIMEOUT_US		(200U * 1000U)

static scmi_lock_t cpucp_scmi_lock;
static spinlock_t cpucp_clkdom_init_spinlock;
static void *cpucp_scmi_handle;

/* Ring the CPUCP doorbell to hand the SCMI channel over for processing. */
static void cpucp_ring_doorbell(struct scmi_channel_plat_info *plat_info)
{
	mmio_write_32(plat_info->db_reg_addr, plat_info->db_modify_mask);
}

static scmi_channel_plat_info_t cpucp_scmi_plat_info = {
	.scmi_mbx_mem = CPUCP_IPC_SEC_BUF_BASE,
	.db_reg_addr = APSS_SHARED_TZ_IPC_INTERRUPT_ADDR,
	.db_preserve_mask = CPUCP_DB_PRESERVE_MASK,
	.db_modify_mask = CPUCP_DB_MODIFY_MASK,
	.ring_doorbell = &cpucp_ring_doorbell,
	.delay = CPUCP_SCMI_POLL_DELAY_US,
	.timeout = CPUCP_SCMI_TIMEOUT_US,
};

static scmi_channel_t cpucp_scmi_channel = {
	.info = &cpucp_scmi_plat_info,
	.lock = &cpucp_scmi_lock,
};

/*
 * cpucp_scmi_clock_enable - issue an SCMI Clock Management CLOCK_CONFIG_SET
 * (enable) command for @clock_id over the CPUCP channel, returning the SCMI
 * status code.
 */
static int cpucp_scmi_clock_enable(void *p, uint32_t clock_id)
{
	mailbox_mem_t *mbx_mem;
	unsigned int token = 0U;
	int ret;
	scmi_channel_t *ch = (scmi_channel_t *)p;

	validate_scmi_channel(ch);

	scmi_get_channel(ch);

	mbx_mem = (mailbox_mem_t *)(ch->info->scmi_mbx_mem);
	mbx_mem->msg_header = SCMI_MSG_CREATE(SCMI_CLOCK_PROTO_ID,
					     SCMI_CLOCK_CONFIG_SET_MSG, token);
	mbx_mem->len = SCMI_CLOCK_CONFIG_SET_MSG_LEN;
	mbx_mem->flags = SCMI_FLAG_RESP_POLL;
	SCMI_PAYLOAD_ARG2(mbx_mem->payload, clock_id,
			  SCMI_CLOCK_CONFIG_SET_ENABLE);

	scmi_send_sync_command(ch);

	/* Get the SCMI return status. */
	SCMI_PAYLOAD_RET_VAL1(mbx_mem->payload, ret);

	scmi_put_channel(ch);

	return ret;
}

/*
 * CPUCP answers the enable before the clock domain is up, and a request that
 * reaches it before then leaves the requested domain disabled. Where the
 * chipset describes an up indication, wait for it.
 */
static void cpucp_clkdom_wait_up(unsigned int clkdom)
{
	uint64_t timeout;

	if (cpucp_clkdom_up(clkdom) < 0) {
		return;
	}

	timeout = timeout_init_us(CPUCP_CLKDOM_UP_TIMEOUT_US);
	while (cpucp_clkdom_up(clkdom) == 0) {
		if (timeout_elapsed(timeout)) {
			ERROR("CPUCP: clock domain %u did not come up\n",
			      clkdom);
			return;
		}
	}
}

/*
 * cpucp_clkdom_init - request CPUCP to enable the clock domain owning the
 * calling core during cold boot.
 *
 * If the calling core is the first core of its clock domain to cold boot, issue
 * an SCMI Clock Management "config set" command to CPUCP to enable the clock
 * domain.
 */
void cpucp_clkdom_init(void)
{
	unsigned int core_pos = plat_my_core_pos();
	uint32_t linear_id;
	int i;

	/* CPU masks are 32-bit, so the core index must fit a 32-bit shift. */
	assert(core_pos < 32U);
	linear_id = 1U << core_pos;

	spin_lock(&cpucp_clkdom_init_spinlock);

	/* Bring up the SCMI channel on first use. */
	if (cpucp_scmi_handle == NULL) {
		cpucp_scmi_handle = scmi_init(&cpucp_scmi_channel, NULL);
		assert(cpucp_scmi_handle != NULL);
	}

	for (i = 0; i < CD_MAX; i++) {
		if ((clkdom_init_status[i] != 0U) ||
		    ((linear_id & clkdom_cpumasks[i].cpumask) == 0U)) {
			continue;
		}

		/*
		 * A domain whose enable CPUCP answered is not requested again,
		 * even if it does not come up: CPUCP leaves later requests for
		 * a domain it left disabled unanswered.
		 */
		if (cpucp_scmi_clock_enable(cpucp_scmi_handle,
					    clkdom_cpumasks[i].clkdom) ==
		    SCMI_E_SUCCESS) {
			cpucp_clkdom_wait_up(clkdom_cpumasks[i].clkdom);
			clkdom_init_status[i] = 1U;
		}

		break;
	}

	spin_unlock(&cpucp_clkdom_init_spinlock);
}

#if defined(CPUCP_SCMI_PD_MPIDR) || defined(CPUCP_SCMI_PD_DOMAIN_ID)
/*
 * POWER_STATE_SET of the CPUCP firmwares that power the cores. The payload
 * has three words: the SCMI {flags, domain_id, power_state}, or, for the
 * firmwares that address a core by its MPIDR, the 64-bit affinity followed
 * by the power state.
 */
#ifdef CPUCP_SCMI_PD_MPIDR
#define CPUCP_CORE_POWER_ON			1U
#define CPUCP_CORE_POWER_OFF			0U
#else
/* Domain id (cluster << 8) | core, SCMI power state values. */
#define CPUCP_CORE_POWER_ON			0x00000000U
#define CPUCP_CORE_POWER_OFF			0x40000000U
#endif

static int cpucp_power_state_set(uint32_t arg0, uint32_t arg1, uint32_t arg2)
{
	mailbox_mem_t *mbx_mem;
	int ret;

	spin_lock(&cpucp_clkdom_init_spinlock);
	if (cpucp_scmi_handle == NULL) {
		cpucp_scmi_handle = scmi_init(&cpucp_scmi_channel, NULL);
		assert(cpucp_scmi_handle != NULL);
	}
	spin_unlock(&cpucp_clkdom_init_spinlock);

	scmi_get_channel(&cpucp_scmi_channel);

	mbx_mem = (mailbox_mem_t *)(cpucp_scmi_plat_info.scmi_mbx_mem);
	mbx_mem->msg_header = SCMI_MSG_CREATE(SCMI_PWR_DMN_PROTO_ID,
					     SCMI_PWR_STATE_SET_MSG, 0U);
	mbx_mem->len = SCMI_PWR_STATE_SET_MSG_LEN;
	mbx_mem->flags = SCMI_FLAG_RESP_POLL;
	SCMI_PAYLOAD_ARG3(mbx_mem->payload, arg0, arg1, arg2);

	scmi_send_sync_command(&cpucp_scmi_channel);

	SCMI_PAYLOAD_RET_VAL1(mbx_mem->payload, ret);

	scmi_put_channel(&cpucp_scmi_channel);

	return ret;
}

int cpucp_core_power_set(u_register_t mpidr, bool power_on)
{
	uint32_t state = power_on ? CPUCP_CORE_POWER_ON : CPUCP_CORE_POWER_OFF;
#ifdef CPUCP_SCMI_PD_MPIDR
	uint64_t aff = mpidr & MPIDR_AFFINITY_MASK;

	return cpucp_power_state_set((uint32_t)aff, (uint32_t)(aff >> 32),
				     state);
#else
	uint32_t domain = ((uint32_t)MPIDR_AFFLVL2_VAL(mpidr) << 8) |
			  (uint32_t)MPIDR_AFFLVL1_VAL(mpidr);

	return cpucp_power_state_set(SCMI_PWR_STATE_SET_FLAG_SYNC, domain,
				     state);
#endif
}
#endif /* CPUCP_SCMI_PD_MPIDR || CPUCP_SCMI_PD_DOMAIN_ID */
