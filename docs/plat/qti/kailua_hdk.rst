Snapdragon 8 Gen 2 (SM8550) HDK
===============================

Trusted Firmware-A (TF-A) platform port for the SM8550 (Kailua) HDK:
3x Cortex-A510, 2x Cortex-A715, 2x Cortex-A710 and 1x Cortex-X3 in one
DynamIQ cluster, with a GIC-700.

Boot flow
---------

TF-A BL2 replaces the TZ image and the FIP payload replaces the UEFI image::

        PBL (ROM) -> XBL -> TF-A BL2 -> TF-A BL31 -> BL33 -> Linux kernel
                                            |
                                             --> OP-TEE as BL32

- XBL authenticates and loads TF-A BL2 from the ``tz_a/b`` partition into
  the TZ region of the system IMEM (0x14680000) and the FIP payload from
  ``uefi_a/b`` into DRAM at 0xa7000000, where XBL loads the UEFI image.
- BL2 parses the FIP and loads BL31 into the secure OS slot of the TZ
  carve-out (0xd8300000), BL32 into the TA area above it (0xd8800000,
  30 MB), and BL33 at 0xa7800000.

Status
------

Tested on the SM8550 QRD: all eight cores start at EL2 with KVM, OP-TEE
passes xtest, and reboot comes back through the full chain.

- BL31 runs the native PSCI: it powers the secondary cores on directly
  (with the complex of the second and third Cortex-A510, and the gold rail
  of cores 3 to 7) and parks cores turned off in BL31, and CPU standby
  (WFI) is the only idle state.
- SYSTEM_RESET and SYSTEM_OFF go through PS_HOLD and the PMK8550 PON over
  the PMIC arbiter v7; on the QRD both work (``PM: Reset by PSHOLD``,
  ``Hard Reset``).
- BL31 enables the apps PDC.
- CPUCP runs from the boot firmware; BL31 programs the SAW4 SRM of both
  APC rails so that CPUCP can set their voltages, and asks CPUCP over SCMI
  to enable the silver clock domain from the boot core when the OS starts
  its first secondary core, and every other domain when its first core
  comes up, so that the kernel's EPSS cpufreq driver can scale them. No
  request is sent at cold boot, while CPUCP may still be initialising.
- BL31 programs the CPU limits management (LMh) blocks of the two cluster
  rails before that, so the clusters are throttled from 95 C and at 105 C
  on their own temperature sensors.
- BL31 services the secure APSS watchdog and hands the non-secure one to
  the normal world.
- BL31 keeps the LPASS audio and PDC hardware module power domains under
  their voting logic and votes for their register retention at cold boot,
  so that the LPASS SMMU state survives their
  power collapse. Not run on the QRD yet.
- BL31 points GPU SMMU aperture slot 0 at GPU SMMU context bank 0 and
  enables the aperture at cold boot, with GPU CX retention on, so that the
  Adreno CP can switch context bank 0 to per-process page tables. It also
  turns on GPU GX register retention, so that the CP trusted microcode
  registers the zap shader start sets survive GX collapse.
- BL31 programs the QUPv3 wrapper 1 and 2 VMIDMTs at cold boot with the
  HLOS VMIDs of the serial engines and GPI channels the boot firmware
  assigns to HLOS, so that their DMA reaches the APPS SMMU on the HLOS
  streams (0xa3 and 0x423 for the serial engines, 0xb6 and 0x436 for
  GPI). Other QUPv3 streams keep the reset bypass VMID, and so does the
  debug UART (QUPv3 1 SE7), which masters no DMA: mapping the debug UART
  breaks Linux s2idle on SM8650.
- TF-A programs no XPU: whether the boot chain protects the TA area that
  holds BL32 is not verified.

The cores report FEAT_MTE2, but the boot firmware sets up no allocation
tag storage (XBL reports "MTE is DISABLED"), and the Cortex-A710 cores lack
the asymmetric tag check fault mode of the other cores, which Linux then
requires on every core. BL31 leaves FEAT_MTE2 disabled (``SCR_EL3.ATA``
clear), and the OS must boot with ``arm64.nomte``.

Not enabled yet
---------------

The Linux EL2 device tree overlay keeps the following blocks disabled:

- the ADSP, CDSP, GPU zap shader and iris video codec: Linux loads and
  starts them through the OP-TEE peripheral authentication service
  (PAS), which needs the Kailua OP-TEE PAS series. FastRPC, audio and the
  NPU in the CDSP depend on the DSPs. Linux asks the secure world to
  protect the iris firmware and buffer windows with a separate call,
  which BL31 does not offer: the PAS has to program those windows when
  it starts the iris firmware;
- the modem, which the Kailua OP-TEE PAS series does not cover.

GPU rendering is not verified on this stack.

Known limitations
-----------------

- With the userspace governor, two cpufreq policies read back a frequency
  other than the one set, also without TF-A in the boot chain on the
  same QRD: the gold policy (policy3) reads 2707200 kHz while busy at a
  request of 2803200 kHz, and the prime policy (policy7) reads 2092800 kHz
  at a request of 595200 kHz. ``cpuinfo_cur_freq`` comes from the EPSS
  domain state register.
- The prime core does not go below about 787 MHz at its 595.2 MHz minimum
  (591 MHz without TF-A in the boot chain), and the gold cores run about 10% above
  low requests. CPUCP sets the EPSS shared rail boost on the gold and
  prime domains, which share the APC1 rail, while a core of the other
  domain is active, and with WFI as the only idle state no core of the
  rail is ever inactive. The fix is a power-down idle state with the PCU
  sequences that let CPUCP see the cores as inactive; clearing the boost
  from BL31 restores 591 MHz but overrides CPUCP's rail management.
- KVM guests hang on the Cortex-A710 and Cortex-X3 cores (CPUs 5 to 7)
  and run on the others. A guest starts with its MMU off, so its first
  instruction fetches are non-cacheable; Linux KVM relies on FEAT_S2FWB
  and does not clean guest pages to the point of coherency, and on these
  cores the fetch returns stale memory (an undefined instruction at the
  guest's entry point). Cleaning the image to PoC from the VMM, or
  starting the guest with ``SCTLR_EL1.I`` set, avoids it. This needs a
  KVM workaround; until then run VMs on CPUs 0 to 4.

How to build
------------

Steps to build TF-A BL2 and the FIP payload::

        $ make CROSS_COMPILE=aarch64-none-elf- PLAT=kailua_hdk SPD=opteed \
            BL32=<path-to-optee-bin> BL33=<path-to-os-bootloader-bin> fip all

        $ ./tools/qti/generate_fip_elf.sh build/kailua_hdk/release/fip.bin \
            0xa7000000

The bl2.elf generated here has to be signed as the TZ image with QTI signing
involved. The fip.elf is signed with
`qtestsign <https://github.com/msm8916-mainline/qtestsign>`__, which only
adds the OEM test signature accepted by devices with secure boot disabled.

--------------

*Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.*
