/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef PLATFORM_DEF_H
#define PLATFORM_DEF_H

#include <glymur_def.h>

#define MAX_IO_HANDLES			2
#define MAX_IO_DEVICES			2
#define MAX_IO_BLOCK_DEVICES		U(1)

/*
 * Glymur EL3 image memory map, the same on every board.
 *
 * BL2 is the reset entry image (RESET_TO_BL2=1) that XBL loads from the tz
 * partition and enters at 0x14693000 in system IMEM. XBL accepts tz segments
 * in IMEM only inside its 80 KB TZ window there, so BL2, including its bss
 * and translation tables, must fit that window.
 *
 * BL31 (1 MB at 0xd7200000) and BL32 (OP-TEE, 2 MB core and 30 MB TA RAM at
 * 0xd7400000) sit in the TZ part of the DDR carve-out the boot firmware keeps
 * from the OS (0xd7000000 to 0xd9dc0000), clear of the TZ device
 * configuration XBL loads at 0xd7180000 and below the DRAM tag area at
 * 0xd9400000.
 *
 * XBL loads the FIP as the APPSBL (uefi partition) at 0xa7000000 and BL2
 * reads it from there. BL33 runs from non-secure DRAM above the FIP window.
 */
#define BL2_BASE			0x14693000
#define BL2_SIZE			0x14000
#define BL2_LIMIT			(BL2_BASE + BL2_SIZE)

#define PLAT_QTI_FIP_IOBASE		0xa7000000
#define PLAT_QTI_FIP_MAXSIZE		0x00800000

#define BL31_BASE			0xd7200000
#define BL31_SIZE			0x00100000
#define BL31_LIMIT			(BL31_BASE + BL31_SIZE)

/*
 * SPMC core manifest (SPD=spmd): the gap between BL31 and BL32, which BL31
 * does not map, so the SPMD can.
 */
#define TOS_FW_CONFIG_BASE		BL31_LIMIT
#define TOS_FW_CONFIG_SIZE		0x00002000

#define BL32_BASE			0xd7400000
#define BL32_SIZE			0x02000000
#define BL32_LIMIT			(BL32_BASE + BL32_SIZE)

#define BL33_BASE			0xa7800000
#define BL33_SIZE			0x00800000

#endif /* PLATFORM_DEF_H */
