/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef KAANAPALI_DEF_H
#define KAANAPALI_DEF_H

#include <common_def.h>
#include <lib/utils_def.h>

#include <qti_board_def.h>
#include <qti_platform_pm.h>

/*----------------------------------------------------------------------------*/
/* Page tables and MMU */
/*----------------------------------------------------------------------------*/
#define MAX_MMAP_REGIONS			(PLAT_QTI_MMAP_ENTRIES)
/* BL2 and its tables fit the 60 KB IMEM window XBL accepts the tz image in. */
#ifdef IMAGE_BL2
#define MAX_XLAT_TABLES				7
#else
#define MAX_XLAT_TABLES				12
#endif

#define PLAT_PHY_ADDR_SPACE_SIZE		(1ULL << 36)
#define PLAT_VIRT_ADDR_SPACE_SIZE		(1ULL << 36)

#define CACHE_WRITEBACK_SHIFT			6
#define CACHE_WRITEBACK_GRANULE			(1 << CACHE_WRITEBACK_SHIFT)

#define PLAT_PERCPU_BAKERY_LOCK_SIZE		(1 * CACHE_WRITEBACK_GRANULE)

/* Boot core: MPIDR Aff1 (core) and Aff2 (cluster) zero. */
#define MPIDR_PRIMARY_CPU			0x0000

/*----------------------------------------------------------------------------*/
/* GIC-700 */
/*----------------------------------------------------------------------------*/
#define PLAT_ARM_GICD_BASE			0x17000000
#define PLAT_ARM_GICR_BASE			0x17080000
/* No memory-mapped CPU interface: the crash report skips it. */
#define QTI_GICC_BASE				0x0

/*----------------------------------------------------------------------------*/
/* Debug UART (GENI), register spaces                                         */
/*----------------------------------------------------------------------------*/
#define PLAT_QTI_UART_BASE			0x00a9c000

#define GENI4_CFG				0x0
#define GENI4_IMAGE_REGS			0x100
#define GENI4_DATA				0x600

#define GENI_STATUS_REG				(GENI4_CFG + 0x00000040)
#define GENI_STATUS_M_GENI_CMD_ACTIVE_MASK	(0x1)
#define UART_TX_TRANS_LEN_REG			(GENI4_IMAGE_REGS + 0x00000170)
#define GENI_M_CMD0_REG				(GENI4_DATA + 0x00000000)
#define GENI_TX_FIFOn_REG			(GENI4_DATA + 0x00000100)

#define GENI_M_CMD_TX				(0x08000000)

/*----------------------------------------------------------------------------*/
/* Peripherals */
/*----------------------------------------------------------------------------*/
#define QTI_SEC_PRNG_BASE			0x010c0000

/*
 * Device address space for mapping, excluding the first 4 KB. It runs to the
 * end of APSS_HM: the CPUCP secure SCMI channel is in CPUCP IMEM.
 */
#define QTI_DEVICE_BASE				0x1000
#define QTI_DEVICE_SIZE				(0x1F000000 - QTI_DEVICE_BASE)

#define QTI_SMEM_BASE				0x81d00000
#define QTI_SMEM_SIZE				0x00200000

/* PMIC arbiter v8; bus 0, with the PMK8850 PON, has the first 2048 channels. */
#define QTI_PMIC_ARB_BASE			0x0B000000UL
#define SPMI_ARB_NUM_CHANNELS			2048U

#define QTI_APSS_HM_BASE			0x17000000

#define QTI_PS_HOLD_REG				0x0C264000

#define QTI_QTIMER_BASE				0x17810000

/* NCC_ARCH block of cluster 0; the other follows one stride apart. */
#define PLAT_NCC_ARCH_BASE			0x19880000U
#define PLAT_NCC_CLUSTER_STRIDE			0x1000000U
/* NCC_PWR_CFG1 ok2EnterC4 of core n is bit 8 + n. */
#define PLAT_NCC_C4_SHIFT			8U
/* Cluster 1 is powered down when BL31 starts. */
#define PLAT_NCC_RVBAR_OWN_CLUSTER

/* LLCC MPU, AND broadcast instance: programs the MPUs of all LLCC channels. */
#define QTI_LLCC_MPU_BASE			0x34C60000
#define QTI_LLCC_MPU_SIZE			0x00003000

/* APSS INTU: SPI edge/level types, one bit per SPI from SPI 0. */
#define QTI_APSS_INTU_SPI_CONFIG(n)		(0x179600f0U + (4U * (n)))

/*----------------------------------------------------------------------------*/
/* Secure interrupts */
/*----------------------------------------------------------------------------*/
#define PLAT_INT_ID_RESET_SGI			(0xf)
#define PLAT_INT_ID_CPU_WAKEUP_SGI		(0x8)

#endif /* KAANAPALI_DEF_H */
