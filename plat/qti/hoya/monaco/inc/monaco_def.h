/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef MONACO_DEF_H
#define MONACO_DEF_H

/*
 * With the PCU driver: two clusters of four cores, with the PLL sequencers of
 * their cluster PLLs and of the cluster 0 gold+ PLL. The last power level of
 * an OS-initiated idle state is in State ID bits [27:24].
 */
#ifdef QTI_PCU_ENABLED
#define PLAT_CLUSTER_COUNT		2
#define QTI_PCU_PLL_SEQ_CTL		{ 0x180880f4U, 0x1808812cU, 0x180980f4U }
#define QTI_LAST_AT_PLVL_SHIFT		24
#endif

#include <hoya_def.h>

/*----------------------------------------------------------------------------*/
/* GIC-600 constants */
/*----------------------------------------------------------------------------*/
#define PLAT_ARM_GICD_BASE		0x17A00000
#define PLAT_ARM_GICR_BASE		0x17A60000

/*----------------------------------------------------------------------------*/
/* PMIC SPMI arbiter v5 */
/*----------------------------------------------------------------------------*/
#define QTI_PMIC_ARB_BASE			0x0C400000UL
#define SPMI_ARB_NUM_CHANNELS			512U

/*----------------------------------------------------------------------------*/
/* SMMU base addresses */
/*----------------------------------------------------------------------------*/
#define APPS_SMMU_BASE			0x15000000
#define GPU_SMMU_BASE			0x03DA0000
#define PCIE_SMMU_BASE			0x15200000

/*----------------------------------------------------------------------------*/
/* IP protected memory (TA execution area)                                    */
/*----------------------------------------------------------------------------*/
#define QTI_PIMEM_BASE			0x1c000000
#define QTI_PIMEM_LIMIT			0x20000000

/*----------------------------------------------------------------------------*/
/* Peripherals base addresses */
/*----------------------------------------------------------------------------*/
#define QTI_SEC_PRNG_BASE			0x10D0000

/*----------------------------------------------------------------------------*/
/* Device address space for mapping. Excluding starting 4K */
/*----------------------------------------------------------------------------*/
#define QTI_DEVICE_BASE				0x1000
#define QTI_DEVICE_SIZE				(0x1C000000 - QTI_DEVICE_BASE)

/*----------------------------------------------------------------------------*/
/* AOP CMD DB address space for mapping */
/*----------------------------------------------------------------------------*/
#define QTI_AOP_CMD_DB_BASE			0x90860000
#define QTI_AOP_CMD_DB_SIZE			0x00020000

/*----------------------------------------------------------------------------*/
/* APSS HM, AOSS and CORE_TOP_CSR registers */
/*----------------------------------------------------------------------------*/
#define QTI_APSS_HM_BASE			0x17800000
#define QTI_AOSS_BASE				0x0b000000
#define QTI_CORE_TOP_CSR_BASE			0x01f00000

/*----------------------------------------------------------------------------*/
/* QTIMER registers                                                           */
/*----------------------------------------------------------------------------*/
#define QTI_QTIMER_BASE				0x17C20000

/*----------------------------------------------------------------------------*/
/* SMEM base address                                                          */
/*----------------------------------------------------------------------------*/
#define QTI_SMEM_BASE				0x90900000
#define QTI_SMEM_SIZE				0x00200000

/*----------------------------------------------------------------------------*/
/* Chipset specific NOC error interrupt IDs.                                  */
/*----------------------------------------------------------------------------*/
#define PLAT_INT_ID_A1_NOC_ERROR		(0xC9)
#define PLAT_INT_ID_A2_NOC_ERROR		(0xEA)
#define PLAT_INT_ID_SYSTEM_NOC_ERROR		(0xC8)
#define PLAT_INT_ID_LPASS_AGNOC_ERROR		(0x143)
#define PLAT_INT_ID_NSP_NOC_ERROR		(0x1CE)

#endif /* MONACO_DEF_H */
