/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef PLATFORM_DEF_H
#define PLATFORM_DEF_H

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

#define ARM_CACHE_WRITEBACK_SHIFT		6
#define CACHE_WRITEBACK_GRANULE			(1 << ARM_CACHE_WRITEBACK_SHIFT)

#define PLAT_PERCPU_BAKERY_LOCK_SIZE		(1 * CACHE_WRITEBACK_GRANULE)

#define MAX_IO_HANDLES				2
#define MAX_IO_DEVICES				2
#define MAX_IO_BLOCK_DEVICES			U(1)

/*----------------------------------------------------------------------------*/
/* GIC-700 */
/*----------------------------------------------------------------------------*/
#define QTI_GICD_BASE				0x17000000
#define QTI_GICR_BASE				0x17080000
/* No memory-mapped CPU interface: the crash report skips it. */
#define QTI_GICC_BASE				0x0

/*----------------------------------------------------------------------------*/
/* Debug UART (QUPv3 1 SE7, GENI), register spaces                           */
/*----------------------------------------------------------------------------*/
#define UART_BASE_ADDR				0x00a9c000
#define PLAT_QTI_UART_BASE			UART_BASE_ADDR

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

/* RPMh command DB, set up by AOP */
#define QTI_AOP_CMD_DB_BASE			0x81c60000
#define QTI_AOP_CMD_DB_SIZE			0x00020000

/* XBL places the SMEM table of contents in the last 4 KB of the 4 MB. */
#define QTI_SMEM_BASE				0x82700000
#define QTI_SMEM_SIZE				0x00400000

/* LLCC MPU, AND broadcast instance: programs the MPUs of all LLCC channels */
#define QTI_LLCC_MPU_BASE			0x34c60000
#define QTI_LLCC_MPU_SIZE			0x00003000

/* AOSS; the apps PDC is at 0x0b200000. */
#define QTI_AOSS_BASE				0x0b000000

/* PMIC arbiter v8; PS_HOLD is the PMK PON on bus 0, SID 0. */
#define QTI_PMIC_ARB_BASE			0x0B000000UL
#define SPMI_ARB_NUM_CHANNELS			2048U

#define QTI_PS_HOLD_REG				0x0C264000

/* TCSR SOC_HW_VERSION: family 0xA023 in [31:16]. */
#define QTI_SOC_REVISION_REG			0x03ad1000

/* NCC_BOOT block of the only cluster. */
#define PLAT_NCC_ARCH_BASE			0x19880000U

/*----------------------------------------------------------------------------*/
/* EL3 image memory map                                                       */
/*----------------------------------------------------------------------------*/
/*
 * XBL loads BL2 from the bl31 partition into the TF-A region of the TZ
 * carve-out (0xd8194000, 804 KB) and enters it at EL3 as it would the
 * stock BL31; BL2 is the reset entry image (RESET_TO_BL2=1) and ignores
 * the arguments.
 *
 * XBL loads the FIP from the uefi partition where the stock UEFI image
 * lives, 0xc6800000, and BL2 reads it from there. The FIP holds BL31,
 * BL32 (OP-TEE) and BL33.
 *
 * BL31 runs from the end of the TF-A region and the stock secure OS region
 * after it, unused once BL31 and BL32 replace the stock secure world, and
 * BL32 from the TA region of the same carve-out. BL33 runs from the UEFI
 * region above the FIP.
 */
#define BL2_BASE				0xd8194000
#define BL2_SIZE				0x0006c000
#define BL2_LIMIT				(BL2_BASE + BL2_SIZE)

#define PLAT_QTI_FIP_IOBASE			0xc6800000
#define PLAT_QTI_FIP_MAXSIZE			0x00800000

#define BL31_BASE				0xd8200000
#define BL31_SIZE				0x00100000
#define BL31_LIMIT				(BL31_BASE + BL31_SIZE)

/*
 * With SPD=spmd, BL2 loads the SPMC core manifest (TOS_FW_CONFIG) into the
 * unused stock secure OS region right after BL31, which BL31 does not map,
 * so that the SPMD can map the manifest page while it parses it.
 */
#define TOS_FW_CONFIG_BASE			BL31_LIMIT
#define TOS_FW_CONFIG_SIZE			0x00002000

#define BL32_BASE				0xd8800000
#define BL32_SIZE				0x02000000
#define BL32_LIMIT				(BL32_BASE + BL32_SIZE)

#define BL33_BASE				0xc7000000
#define BL33_SIZE				0x00800000

#endif /* PLATFORM_DEF_H */
