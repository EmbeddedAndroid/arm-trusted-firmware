/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef PLATFORM_DEF_H
#define PLATFORM_DEF_H

#include <kaanapali_def.h>

#define MAX_IO_HANDLES			2
#define MAX_IO_DEVICES			2
#define MAX_IO_BLOCK_DEVICES		U(1)

/*
 * Kaanapali MTP EL3 image memory map.
 *
 * BL2 is the reset entry image (RESET_TO_BL2=1) that XBL loads from the tz
 * partition and enters at 0x1468e000 in system IMEM. XBL accepts tz segments
 * in IMEM only inside its 60 KB TZ window there, so BL2, including its bss
 * and translation tables, must fit that window.
 *
 * BL31 (1 MB at 0xd8200000) and BL32 (OP-TEE, 2 MB core and 30 MB TA RAM at
 * 0xd8800000) sit in the TZ part of the DDR carve-out the boot firmware keeps
 * from the OS (0xd8000000 + 0x7da0000), above the access control and XBL
 * data XBL keeps at its base.
 *
 * XBL loads the FIP as the APPSBL (uefi partition) at 0xc6800000 and BL2
 * reads it from there. BL33 runs from the rest of the APPSBL window XBL
 * reserves (0xc4800000 + 48 MB).
 */
#define BL2_BASE			0x1468e000
#define BL2_SIZE			0xf000
#define BL2_LIMIT			(BL2_BASE + BL2_SIZE)

#define PLAT_QTI_FIP_IOBASE		0xc6800000
#define PLAT_QTI_FIP_MAXSIZE		0x00500000

#define BL31_BASE			0xd8200000
#define BL31_SIZE			0x00100000
#define BL31_LIMIT			(BL31_BASE + BL31_SIZE)

#define BL32_BASE			0xd8800000
#define BL32_SIZE			0x02000000
#define BL32_LIMIT			(BL32_BASE + BL32_SIZE)

#define BL33_BASE			0xc7000000
#define BL33_SIZE			0x00800000

#endif /* PLATFORM_DEF_H */
