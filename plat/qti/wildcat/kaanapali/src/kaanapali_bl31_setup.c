/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <common/debug.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <platform_def.h>
#include <qti_plat.h>
#include <qti_xpu4.h>

/*
 * APSS INTU SPI types: one bit per SPI from SPI 0. The INTU resets with every
 * SPI typed level (bit set), and the GIC sees an edge interrupt as a level
 * one until its bit is cleared. The table lists the edge-triggered SPIs.
 */
static const uint32_t intu_edge_spis[] = {
	0x02800000, 0x00000000, 0x02002300, 0x06000000,
	0x00000000, 0x00000000, 0x00000a80, 0x04140000,
	0x206c8198, 0x00fc0040, 0x34000000, 0xfb180000,
	0x200007ff, 0xfc329c03, 0xebe093cf, 0x00000000,
	0x00007ff0, 0x00000000, 0xee000000, 0x00000001,
	0x8182700e, 0x48000001, 0xfe000000, 0x00000007,
	0x00000000, 0x00000000, 0x00000000, 0x00780000,
	0x00000000, 0x00000000, 0x00000000,
};

/* LPASS LPI AON master port MPU, on the LPASS path to DDR */
#define LPASS_LPIAON_MPU_BASE		0x07f30000U
#define LPIAON_MPU_LLCC_LPI_RG		1U

/* LLCC LPI region in DDR, end exclusive */
#define LLCC_LPI_BASE			0xff800000ULL
#define LLCC_LPI_END			0x100000000ULL

/*
 * Open the LLCC LPI region to the LPASS Q6 and the apps non-secure domain at
 * the LPI AON MPU, which denies client accesses outside its enabled
 * resource groups.
 */
static void lpass_lpiaon_mpu_init(void)
{
	const uintptr_t b = LPASS_LPIAON_MPU_BASE;
	const unsigned int rg = LPIAON_MPU_LLCC_LPI_RG;
	const uint32_t qads = XPU4_QAD_APPS | XPU4_QAD_NS | XPU4_QAD_LPASS_Q6;

	/* XBL leaves the group unused; never take one over. */
	if ((mmio_read_32(b + XPU4_RGCR1(rg)) & XPU4_RGCR1_RGE) != 0U) {
		WARN("LPASS: LPI AON MPU RG%u in use, LLCC LPI left closed\n",
		     rg);
		return;
	}

	qti_xpu4_rg_open(b, rg, LLCC_LPI_BASE, LLCC_LPI_END, qads);
}

void plat_qti_bl31_setup_post(void)
{
	unsigned int i;

	lpass_lpiaon_mpu_init();

	for (i = 0U; i < ARRAY_SIZE(intu_edge_spis); i++) {
		mmio_clrbits_32(QTI_APSS_INTU_SPI_CONFIG(i), intu_edge_spis[i]);
	}
}
