/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTIMER_DEFS_H
#define QTIMER_DEFS_H

/*
 * APSS QTimer: frame 0 belongs to Linux (the arm,armv7-timer-mem node),
 * frame 2 is the secure timer and frames 3, 4 and 5 are the NCC cluster
 * sleep timers. Interrupts are SPI 10, 11, 12 and 13 of frames 2 to 5.
 */
#define QTI_QTIMER_BASE			0x17810000

#define QTIMER0_F2V1_BASE_ADDRESS	QTI_QTIMER_BASE + 0x5000
#define QTIMER0_F3V1_BASE_ADDRESS	QTI_QTIMER_BASE + 0x7000
#define QTIMER0_F4V1_BASE_ADDRESS	QTI_QTIMER_BASE + 0x9000
#define QTIMER0_F5V1_BASE_ADDRESS	QTI_QTIMER_BASE + 0xb000

#define QTIMER_NBR_FRAMES		7

#define TIMER_SEC_CP15_INT_ID		29
#define TIMER_SEC_QTMR_INT_ID		42
#define TIMER_SEC_QTMR_FR3_INT_ID	43
#define TIMER_SEC_QTMR_FR4_INT_ID	44
#define TIMER_SEC_QTMR_FR5_INT_ID	45

#define QTI_QTIMER_NCC_SECURE_FRAMES	0x38

/* Frames 2 to 5 are secure: CNTNSAR leaves frames 0, 1 and 6 to Linux. */
#define QTI_QTIMER_NSAR			0x43

#endif /* QTIMER_DEFS_H */
