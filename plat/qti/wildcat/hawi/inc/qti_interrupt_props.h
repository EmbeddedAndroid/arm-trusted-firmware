/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_INTERRUPT_PROPS_H
#define QTI_INTERRUPT_PROPS_H

#include <bl31/interrupt_mgmt.h>
#include <common/interrupt_props.h>

#include <watchdog_defs.h>

/* The EL3 interrupts: priority, group and trigger, set at cold boot. */
static const interrupt_prop_t qti_interrupt_props[] = {
	INTR_PROP_DESC(WDOG_BARK_INT_ID, GIC_HIGHEST_SEC_PRIORITY,
		       INTR_TYPE_EL3, GIC_INTR_CFG_EDGE),
	INTR_PROP_DESC(WDOG_NSEC_BITE_INT_ID, GIC_HIGHEST_SEC_PRIORITY,
		       INTR_TYPE_EL3, GIC_INTR_CFG_EDGE),
};

#endif /* QTI_INTERRUPT_PROPS_H */
