/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef GLYMUR_DEF_H
#define GLYMUR_DEF_H

#include <common_def.h>
#include <lib/utils_def.h>

#include <qti_board_def.h>
#include <qti_platform_pm.h>

/*----------------------------------------------------------------------------*/
/* Page tables and MMU */
/*----------------------------------------------------------------------------*/
#define MAX_MMAP_REGIONS			(PLAT_QTI_MMAP_ENTRIES)
#define MAX_XLAT_TABLES				12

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
/* Debug UART (QUPv3 2 SE5, GENI), register spaces                           */
/*----------------------------------------------------------------------------*/
#define PLAT_QTI_UART_BASE			0x00894000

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

/* Device address space for mapping, excluding the first 4 KB. */
#define QTI_DEVICE_BASE				0x1000
#define QTI_DEVICE_SIZE				(0x1C000000 - QTI_DEVICE_BASE)

#define QTI_SMEM_BASE				0xffe00000
#define QTI_SMEM_SIZE				0x00200000

/* PMIC arbiter v8; bus 0, with the PMK8850 PON, has the first 1024 channels. */
#define QTI_PMIC_ARB_BASE			0x0B000000UL
#define SPMI_ARB_NUM_CHANNELS			1024U

#define QTI_APSS_HM_BASE			0x17000000

#define QTI_PS_HOLD_REG				0x0C264000

#define QTI_QTIMER_BASE				0x17810000

/* NCC_ARCH block of cluster 0; the others follow one stride apart. */
#define PLAT_NCC_ARCH_BASE			0x19880000U
#define PLAT_NCC_CLUSTER_STRIDE			0x1000000U
/* ok2EnterC4 of core n is bit 8 + n of NCC_PWR_CFG1 (six cores a cluster). */
#define PLAT_NCC_C4_SHIFT			8U
/* Clusters 1 and 2 are powered down when BL31 starts. */
#define PLAT_NCC_RVBAR_OWN_CLUSTER

/* APSS INTU: SPI edge/level types, one bit per SPI from SPI 0. */
#define QTI_APSS_INTU_SPI_CONFIG(n)		(0x176900f0U + (4U * (n)))

/*
 * CPUCP reports its part of the CPU subsystem init in a RISC-V spare
 * register and takes the APSS answer in its AP2CPUCP command register.
 */
#define QTI_CPUCP_SYSINI_STATE			0x1887e030U
#define QTI_CPUCP_AP2CPUCP_CMD			0x18838104U

/*
 * Boot cookies of the clusters' power domain processors (PDPs), one every
 * stride from the first, in the PDP shared memory.
 */
#define QTI_PDP_SHARED_BASE			0x81e00000U
#define QTI_PDP_SHARED_SIZE			0x00200000U
#define QTI_PDP_BOOT_COOKIE_BASE		0x81e5a000U
#define QTI_PDP_BOOT_COOKIE_STRIDE		0x40000U

/*----------------------------------------------------------------------------*/
/* Secure interrupts */
/*----------------------------------------------------------------------------*/
#define PLAT_INT_ID_RESET_SGI			(0xf)
#define PLAT_INT_ID_CPU_WAKEUP_SGI		(0x8)
/* Secure physical timer, wakes the boot core during the CPUCP handshake. */
#define PLAT_INT_ID_SEC_TIMER_PPI		(29)

#endif /* GLYMUR_DEF_H */
