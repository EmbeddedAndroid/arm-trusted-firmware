/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef SPMI_ARB_REGS_H
#define SPMI_ARB_REGS_H

/*
 * PMIC arbiter v8: the channel map sits 0x3000 into the core registers and
 * holds a 5-bit SID next to the peripheral ID, the bus 0 ownership table
 * starts 0x2a000 into them, and the channel register blocks are 512 bytes
 * apart in a region of their own.
 */
#define PMIC_ARB_CORE_REG_BASE_OFFS		0x1400000UL
#define PMIC_ARB_CORE_REGISTERS_REG_BASE_OFFS	0x1900000UL
#define SPMI_CFG_REG_BASE_OFFS			0x142A000UL
#define PMIC_ARB_REG_ADDRP_OFFS			0x3000UL
#define PMIC_ARB_CHNLN_STRIDE			0x200UL

#define PMIC_ARB_REG_ADDRP_SID_BMSK		0x1f00UL
#define PMIC_ARB_REG_ADDRP_SID_SHFT		8U
#define PMIC_ARB_REG_ADDRP_ADDRESS_BMSK	0xffUL
#define PMIC_ARB_REG_ADDRP_ADDRESS_SHFT	0U

#include <spmi_arb.h>

#endif /* SPMI_ARB_REGS_H */
