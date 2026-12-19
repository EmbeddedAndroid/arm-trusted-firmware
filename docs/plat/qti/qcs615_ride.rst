QCS615 Ride
===========

TF-A port for the QCS615 Ride, a Talos board booted by XBL, in
``plat/qti/hoya/talos/qcs615_ride``. ``PLAT=qcs615`` beside it is the
coreboot flow with QTISECLIB.

Tested with the XBL of the QCS615 boot binaries 00142. As on
:ref:`Dragonwing RB3 Gen 2 development platform`, XBL loads BL2 from the
``tz`` partition into system IMEM and the FIP ELF from the ``uefi``
partition to ``0x9fc00000``; BL2 loads BL31 and BL32 (pIMEM) and BL33 from
the FIP. The debug UART is QUPv3 wrap 0 SE 0 at ``0x880000``.

How to build
------------

OP-TEE (BL32): ``PLATFORM=qcom-talos``, use ``out/arm/core/tee-raw.bin``.
It runs from pIMEM at ``0x1c300000``, after BL31, in the 3 MiB pIMEM window
1 that XBL sets up; its TA RAM is pIMEM window 2, backed by the TZ Apps
region ``0x87a00000`` to ``0x89600000``, which Linux must leave out of its
memory.

U-Boot (BL33)::

	$ make qcom_qcs615_defconfig tfa-optee.config
	$ make

``tfa-optee.config`` must enable ``CONFIG_OPTEE_LIB`` so that U-Boot passes
the OP-TEE node to Linux; until it is merged that needs "board: qualcomm:
tfa-optee: enable the OP-TEE library"
(https://lore.kernel.org/all/20260928-monaco-ventuno-q-v2-1-0e046c8242be@oss.qualcomm.com/).

TF-A::

	$ make CROSS_COMPILE=aarch64-none-elf- PLAT=qcs615_ride SPD=opteed \
	    BL32=<path-to-tee-raw.bin> BL33=<path-to-u-boot.bin> fip all
	$ ./tools/qti/generate_fip_elf.sh build/qcs615_ride/release/fip.bin \
	    0x9fc00000

With ``SPD=spmd SPMD_SPM_AT_SEL2=0``, BL31 runs the SPMD with OP-TEE as the
S-EL1 SPMC; the SPMC core manifest (``TOS_FW_CONFIG``) is loaded in the last
8 KiB of the BL31 pIMEM window, which BL31 does not map.

How to sign
-----------

XBL authenticates the ``tz`` image with the QTI authenticator even with
secure boot disabled, so ``bl2.elf`` needs a QTI RSA signature for ``tz``.
Sign ``fip.elf`` with `qtestsign <https://github.com/msm8916-mainline/qtestsign>`__
(OEM test signature, accepted only in non-secure mode). Secure boot
devices need their production keys.

How to flash
------------

In the board's ``qcomflash`` package replace ``tz.mbn`` with the signed BL2
and ``uefi.elf`` with ``fip.elf``, then flash with
`qdl <https://github.com/linux-msm/qdl>`__.

Limitations
-----------

- Idle: CPU standby (WFI) only; the power-collapse idle states of the
  Talos device tree and PSCI SYSTEM_SUSPEND are refused.
- No CPU frequency scaling: the CPUs run at the frequencies XBL leaves.
- No access control driver: carve-out protection is what XBL set up, and
  QTI SiP MEM_ASSIGN is accepted as a no-op (for FastRPC ``qcom,vmids``)
  without restricting the memory.
- PON interrupts: XBL leaves the PMIC PON interrupt master select
  (``INT_MID_SEL``) away from the apps and BL31 does not change it, so the
  power key and RESIN interrupts reach Linux only once it routes them.

--------------

*Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.*
