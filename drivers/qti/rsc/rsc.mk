#
# Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# SPDX-License-Identifier: BSD-3-Clause
#
# Apps RSC sequencer driver
#

$(eval $(call add_define,QTI_RSC_ENABLED))

RSC_DRV_PATH := drivers/qti/rsc

# Lemans and Monaco share the hoya apps RSC and its sequences.
ifneq ($(filter lemans monaco,$(CHIPSET)),)
RSC_COMMON := $(RSC_DRV_PATH)/hoya
else
$(error "Apps RSC sequences are not defined for $(CHIPSET)")
endif

PLAT_INCLUDES += \
	-I$(RSC_COMMON)

BL31_SOURCES += \
	$(RSC_DRV_PATH)/rsc.c					\
	$(RSC_COMMON)/rsc_cfg.c
