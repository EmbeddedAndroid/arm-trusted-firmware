/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef WATCHDOG_DEFS_H
#define WATCHDOG_DEFS_H

#include <lib/utils_def.h>

/*
 * Secure APSS watchdog, serviced by BL31 through the APSEC back-end: the
 * same timer as the non-secure APSS watchdog (reset, enable, bark and
 * bite time registers), in a frame only the secure world can reach.
 */
#define WDOG_REG_BASE			0x17908000

#define WDOG_RESET_ADDR			(WDOG_REG_BASE + 0x4)
#define RESET				0x1
#define WDOG_CTL_ADDR			(WDOG_REG_BASE + 0x8)
#define ENABLE_BIT			BIT(0)
#define UNMASKED_INT_EN_BIT		BIT(1)
#define WDOG_BARK_ADDR			(WDOG_REG_BASE + 0x10)
#define WDOG_BITE_ADDR			(WDOG_REG_BASE + 0x14)

/* Secure watchdog bark, non-secure APSS watchdog bite. */
#define WDOG_BARK_INT_ID		58U
#define WDOG_NSEC_BITE_INT_ID		33U

#endif /* WATCHDOG_DEFS_H */
