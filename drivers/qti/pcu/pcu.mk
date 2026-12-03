#
# Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# SPDX-License-Identifier: BSD-3-Clause
#
# APSS power control unit (PCU) and apps RSC low-power sequences
#

$(eval $(call add_define,QTI_PCU_ENABLED))

PCU_DRV_PATH := drivers/qti/pcu

# Lemans and Monaco run the same sequences.
ifeq ($(filter lemans monaco,$(CHIPSET)),)
$(error "PCU sequences are not defined for $(CHIPSET)")
endif

BL31_SOURCES += \
	$(PCU_DRV_PATH)/pcu.c					\
	$(PCU_DRV_PATH)/hoya/pcu_cfg.c
