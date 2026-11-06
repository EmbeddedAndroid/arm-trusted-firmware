/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <common/debug.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>
#include <lib/xlat_tables/xlat_tables_v2.h>

#include <glymur_plat.h>
#include <platform_def.h>
#include <qti_plat.h>

/*
 * APSS INTU SPI types: one bit per SPI from SPI 0. The INTU resets with every
 * SPI typed level (bit set), and the GIC sees an edge interrupt as a level
 * one until its bit is cleared. The table lists the edge-triggered SPIs.
 */
static const uint32_t intu_edge_spis[] = {
	0x029f8000, 0x00000000, 0xc2006320, 0x04000000,
	0x00000000, 0x00000000, 0x1c000a80, 0x04140000,
	0x203cc198, 0x00fc0000, 0x04000000, 0xf8000000,
	0x200007ff, 0xfc308010, 0x60001fc8, 0x00000000,
	0x00000000, 0x00000000, 0x0e000000, 0x00000000,
	0x0000700e, 0x08000001, 0x00000000, 0x00000006,
	0x00000000, 0x00000000, 0x1f800000, 0x00000000,
	0x00000000, 0xd4000000, 0x00000037,
};

static void intu_init(void)
{
	unsigned int i;

	for (i = 0U; i < ARRAY_SIZE(intu_edge_spis); i++) {
		mmio_clrbits_32(QTI_APSS_INTU_SPI_CONFIG(i), intu_edge_spis[i]);
	}
}

void plat_qti_bl31_setup_post(void)
{
	if (qti_mmap_add_dynamic_region(QTI_PDP_SHARED_BASE, QTI_PDP_SHARED_SIZE,
					MT_DEVICE | MT_RO | MT_NS) != 0) {
		ERROR("PDP: cannot map the boot cookies\n");
		panic();
	}

	glymur_cpucp_sysini_sync();
	glymur_ncc_lpm_off();
	intu_init();
}
