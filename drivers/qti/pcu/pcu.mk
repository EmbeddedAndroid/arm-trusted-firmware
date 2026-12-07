#
# Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# SPDX-License-Identifier: BSD-3-Clause
#
# APSS power control unit (PCU) driver
#

PCU_DRV_PATH := drivers/qti/pcu

# Lemans and Monaco run the same sequences.
ifneq ($(filter lemans monaco,$(CHIPSET)),)
PCU_CFG := $(PCU_DRV_PATH)/hoya/pcu_cfg.c
else
PCU_CFG := $(PCU_DRV_PATH)/$(CHIPSET)/pcu_cfg.c
endif

BL31_SOURCES += \
	$(PCU_DRV_PATH)/pcu.c					\
	$(PCU_CFG)
