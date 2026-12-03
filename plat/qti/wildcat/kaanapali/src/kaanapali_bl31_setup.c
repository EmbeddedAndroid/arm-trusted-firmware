/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <platform_def.h>
#include <qti_plat.h>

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

void plat_qti_bl31_setup_post(void)
{
	unsigned int i;

	for (i = 0U; i < ARRAY_SIZE(intu_edge_spis); i++) {
		mmio_clrbits_32(QTI_APSS_INTU_SPI_CONFIG(i), intu_edge_spis[i]);
	}
}
