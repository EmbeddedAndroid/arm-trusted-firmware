/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef HOYA_QUP_H
#define HOYA_QUP_H

#include <stddef.h>
#include <stdint.h>

/* VMIDs of the HLOS QUPv3 streams: serial engines and GPII channels, GSI */
#define HOYA_QUP_VMID_AP		3U
#define HOYA_QUP_VMID_AP_GSI		0x16U

/* An internal SID of a QUPv3 wrapper VMIDMT and the VMID it gets. */
struct hoya_qup_sid {
	uint8_t sid;
	uint8_t vmid;
};

/*
 * A QUPv3 wrapper: its VMIDMT, the TZ vote and branch of its AHB clock, and
 * the internal SIDs that go to HLOS.
 */
struct hoya_qup_wrapper {
	uintptr_t vmidmt;
	uintptr_t vote;
	uint32_t vote_bit;
	uintptr_t cbcr;
	const struct hoya_qup_sid *map;
	size_t count;
};

/*
 * Internal SIDs: GPII n channels n, serial engine n 0x10 + n, GPII n GSI
 * 0x20 + n.
 */
#define HOYA_QUP_GPII(n)		{ (n), HOYA_QUP_VMID_AP }
#define HOYA_QUP_SE(n)			{ 0x10U + (n), HOYA_QUP_VMID_AP }
#define HOYA_QUP_GSI(n)			{ 0x20U + (n), HOYA_QUP_VMID_AP_GSI }

/* Provided by the chipset. */
extern const struct hoya_qup_wrapper hoya_qup_wrappers[];
extern const size_t hoya_qup_wrapper_count;

void hoya_qup_init(void);

#endif /* HOYA_QUP_H */
