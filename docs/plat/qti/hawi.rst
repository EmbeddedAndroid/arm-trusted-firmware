Hawi (SM8975)
=============

Trusted Firmware-A (TF-A) platform port for the SM8975 (Hawi): one cluster
of eight Qualcomm Oryon cores (MPIDR Aff1 0 to 7), with a GIC-700 whose
extended SPI range carries most peripheral interrupts.

``PLAT=hawi`` builds TF-A BL2 and BL31 that boot without BL31QTILIB. BL31
uses the Wildcat family code that does not depend on the library (core
position, reset and panic handlers, power domain tree, the Oryon CPU
operations) and the native power and SiP back-ends of the common QTI code.

Boot flow
---------

TF-A BL2 goes into the ``bl31`` partitions, in place of the stock BL31, and
the FIP payload into the ``uefi`` partitions::

        PBL (ROM) -> XBL -> TF-A BL2 -> TF-A BL31 -> BL33 -> Linux kernel
                                            |
                                             --> OP-TEE as BL32

- XBL authenticates and loads TF-A BL2 from ``bl31_a/b`` into the TF-A
  region of the TZ carve-out at 0xd8194000 and enters it at EL3, as it
  would the stock BL31. XBL loads the FIP payload from ``uefi_a/b`` into
  DRAM at 0xc6800000, where the stock UEFI image is loaded.
- BL2 parses the FIP and loads BL31 at 0xd8200000 (1 MB) and BL32 at
  0xd8800000 (OP-TEE ``PLATFORM=qcom-hawi``), both in the TZ carve-out at
  0xd8000000, which the normal world must keep out of (reserved memory in
  the device tree BL33 passes on), and BL33 at 0xc7000000.
- XBL still loads the stock secure OS from ``tz_a/b``; it is never entered.

Status
------

- At setup BL31 hands the boot core over to CPUCP (an SCMI reset of the
  boot core's domain on the secure channel, then WFI until CPUCP
  acknowledges in its RISC-V spare register). Only then does CPUCP answer
  the performance domain requests Linux sends for cpufreq. A CPUCP
  firmware that never acknowledges hangs the boot there.
- CPU_ON asks CPUCP, over its secure SCMI channel, to power a core up for
  its first start (power domain ``(cluster << 8) | core``), after powering
  the core's GIC redistributor; the core starts at the warm boot entry
  point through NCC_RVBAR. The channel address (0x18b32c00) is set by the
  CPUCP firmware; a CPUCP firmware that places it elsewhere needs
  ``CPUCP_SCMI_SEC_CH`` changed.
- CPU_OFF parks the core in BL31 with its MMU off; CPU_ON releases it to the
  warm boot entry point.
- CPU_SUSPEND accepts WFI (``0x00000001``) and core C4 (``0x00000004``),
  both standby states. For C4 BL31 sets the core's ok2EnterC3 and
  ok2EnterC4 bits in ``NCC_PWR_CFG1`` around the WFI: the NCC powers the
  core down with its context saved and resumes it after the WFI on the next
  interrupt. In OS-initiated mode it also accepts the cluster and system
  states of the device tree (``0x01000054`` and ``0x0200c354``). For the
  cluster state the last core allows the NCC cluster CL5 power-down: it
  moves the earliest architected timer deadline of the cluster to the
  QTimer frame 3 cluster sleep timer and notifies CPUCP; the first core out
  restores the MPAM LLC defaults CL5 loses. The system state adds nothing
  to CL5. SYSTEM_SUSPEND is not offered.
- BL31 clears the NCC core and cluster low-power enables it finds set in
  ``NCC_PWR_CFG1``, so idle cores enter C4 only on a C4 request and the
  cluster enters CL5 only on a cluster state request.
- BL31 owns QTimer frames 2 to 5 (secure timer and cluster sleep timers);
  frames 0, 1 and 6 stay accessible to the non-secure world.
- BL31 services the secure APSS watchdog.
- BL31 gives the apps PDC inputs to the HLOS DRV (DRV2), except the two
  trustzone SPMI inputs and the LPASS watchdog, which stay with DRV0, so
  that the interrupt type and enable Linux programs through the DRV2
  window take effect. It leaves the PDC sequencer, TCSes and enable as
  the boot chain leaves them.
- BL31 maps the serial engines and GPI channels of QUPv3 1 to 4 that the
  device tree gives Linux in the wrapper VMIDMTs, to the HLOS VMIDs (3, and
  0x16 for the GSI of a GPI channel), and enables a VMIDMT bank left
  disabled, so that this DMA reaches the APPS SMMU on the streams the
  device tree describes. Streams nobody maps keep the boot
  firmware's handling, and the debug UART (QUPv3 1 SE7) stays unmapped.
- SYSTEM_RESET and SYSTEM_OFF go through PS_HOLD and the PMIC PON over the
  PMIC arbiter v8.
- BL31 implements the SiP GPU register setup the Adreno driver asks for
  before it starts the GMU: the software feature fuses (LPAC, ray tracing,
  fast blend, MALU), the GPU slices the part has, the hardware frequency
  limit, the CBCAST voltage notifications of the GFX, MXG, GBX and CX VRMs
  (addresses from the RPMh command DB at 0x81c60000), the CX and MX GPU
  droop monitors (GDPM) with the leakage values from the fuses, and the
  routing of the eleven GPU temperature sensors of TSENS5. BCL and CLX
  are not set up.
- BL31 points the GPU SMMU aperture slots at the GPU SMMU context banks
  the Adreno driver asks for through the SiP CP_SMMU_APERTURE call.
- SMEM is the 4 MB region the device tree reserves at 0x82700000.
- At cold boot BL31 sets LPASS up for the ADSP: it opens the LLCC LPI region
  (0xff800000, 8 MB) at the LPASS LPI AON MPU to the apps, non-secure and
  QAD 2 domains, adds the apps non-secure domain to the LLCC MPU resource
  groups of the SMEM partitions shared with the ADSP or the CDSP (AND
  broadcast instance ``0x34c60000``), hands the LPASS PDC_HM GDSC back to
  its own control and releases the LPASS boot IMEM.
- Besides those two MPUs, TF-A programs no XPU, no SMMU and no PDC, and
  leaves the APSS SPI trigger types as the boot firmware set them.

How to build
------------

Steps to build TF-A BL2 and the FIP payload::

        $ make CROSS_COMPILE=aarch64-none-elf- PLAT=hawi SPD=opteed \
            BL32=<path-to-optee-bin> BL33=<path-to-os-bootloader-bin> fip all

For FF-A with OP-TEE as the S-EL1 SPMC, build with ``SPD=spmd
SPMD_SPM_AT_SEL2=0`` and OP-TEE with ``CFG_CORE_SEL1_SPMC=y``. The FIP then
also carries the SPMC core manifest, built from BL32_BASE and BL32_SIZE,
which BL2 loads at 0xd8300000, right after BL31, for the SPMD. The normal
world then finds OP-TEE over FF-A, without an OP-TEE device tree node.

bl2.elf has to be signed for the ``bl31`` partition as the BL31 image, with
QTI signing involved, as XBL authenticates it even with secure boot
disabled. The FIP goes into the ``uefi`` partition as an ELF
with one loadable segment at 0xc6800000, padded to a multiple of 4 KB, with
``e_machine`` EM_ARM as the stock UEFI image has, and signed for the UEFI
image ID.

--------------

*Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.*
