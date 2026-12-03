/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef AGATTI_DEF_H
#define AGATTI_DEF_H

#include <bruin_def.h>

/* GIC-500 */
#define PLAT_ARM_GICD_BASE			0x0F200000
#define PLAT_ARM_GICR_BASE			0x0F300000

/* APSS QTimer control base (CNTCTLBase) */
#define QTI_QTIMER_BASE				0x0F120000

/* APSS per-core power controllers, as on MSM8916 */
#define AGATTI_APCS_ALIAS_ACS(core)		(0x0F188000 + (core) * 0x10000)

/* Debug UART: QUPv3 wrap 0, serial engine 4 */
#define PLAT_QTI_UART_BASE			0x04A90000

/* Memory map */
#define QTI_DEVICE_SIZE				(0x10000000 - QTI_DEVICE_BASE)

#define QTI_PIMEM_LIMIT				0x10500000

#define QTI_SMEM_BASE				0x46000000

/* TCSR, which holds the xPU and VMIDMT error status and enable registers. */
#define AGATTI_TCSR_REGS_BASE			0x003c0000

#endif /* AGATTI_DEF_H */
