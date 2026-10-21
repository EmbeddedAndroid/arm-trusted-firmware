/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef LANAI_DEF_H
#define LANAI_DEF_H

#include <hoya_def.h>

/*----------------------------------------------------------------------------*/
/* GIC-700 constants (8 redistributor frames, 0x40000 apart) */
/*----------------------------------------------------------------------------*/
#define PLAT_ARM_GICD_BASE			0x17100000
#define PLAT_ARM_GICR_BASE			0x17180000

/*----------------------------------------------------------------------------*/
/* UART related constants (QUPv3 wrapper 2 SE7, the QRD debug UART). */
/*----------------------------------------------------------------------------*/
#define PLAT_QTI_UART_BASE			0x0089c000

/*----------------------------------------------------------------------------*/
/* Peripherals base addresses */
/*----------------------------------------------------------------------------*/
#define QTI_SEC_PRNG_BASE			0x010c0000

/*----------------------------------------------------------------------------*/
/* Device address space for mapping. Excluding starting 4K */
/*----------------------------------------------------------------------------*/
#define QTI_DEVICE_BASE				0x1000
#define QTI_DEVICE_SIZE				(0x1C000000 - QTI_DEVICE_BASE)

/*----------------------------------------------------------------------------*/
/* AOP CMD DB address space for mapping */
/*----------------------------------------------------------------------------*/
#define QTI_AOP_CMD_DB_BASE			0x81c60000
#define QTI_AOP_CMD_DB_SIZE			0x00020000

/*----------------------------------------------------------------------------*/
/* SMEM base address */
/*----------------------------------------------------------------------------*/
#define QTI_SMEM_BASE				0x81d00000
#define QTI_SMEM_SIZE				0x00200000

/*----------------------------------------------------------------------------*/
/* PMIC arbiter v7, bus 0 */
/*----------------------------------------------------------------------------*/
#define QTI_PMIC_ARB_BASE			0x0B000000UL
#define SPMI_ARB_NUM_CHANNELS			896U

/*----------------------------------------------------------------------------*/
/* QTIMER registers */
/*----------------------------------------------------------------------------*/
#define QTI_QTIMER_BASE				0x17420000

#endif /* LANAI_DEF_H */
