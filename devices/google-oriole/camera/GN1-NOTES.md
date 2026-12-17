# Pixel 6 main camera (Samsung S5KGN1, C-PHY): where it stands

Status 2026-11-29: the link locks and counts frames, every frame is zero.
The same point M8 reached in September ("link locks, sensor streams, no
image lines yet").

## What is proven

- The sensor answers and streams. With its colour bars on, frames are
  still zero, so the sensor's analog side is not the cause.
- Sensor setup: omamobile's data-file driver (linux-omamobile
  `drivers/media/i2c/s5kgn1.c`) runs Google's own initialisation (1565
  writes) and modes, extracted from the owner's factory image. Same result.
- Link rate: Google runs the GN1 at 931 229 968 Hz (1862 Msps on the wire);
  M8's tree used 798 MHz (1596 Msps). Same result at either.
- PHY: Google's C-PHY sequence at 1862 Msps for 3 trios, recorded from the
  HAL, is exactly M8's `gs101_dcphy_hal_cphy_set` (patch 0110's profile 0):
  bias 0x10 0x110 0x3223 0 0x40; per trio enable first, 0x1450, 0x9,
  0x82b8, 0x1, 0x8600, 0x4000, 0x200, 0x638, 0x40, settle 7, 0x32, 0x1503,
  0x32. Samsung's Exynos 2100 values (profile 2) and enable-last (profile 1)
  give the same result.
- Settle 2-12: frames counted, data zero; 14 and up: no frames.
- CSIS clock 400-1066 MHz, PHY_CMN_CTRL data enables 0x7 or 0xF, pixel
  mode quad or octa: no change.
- INT_SRC1 at 0x1C, bits 1, 2, 3, 4 and 6 set continuously. These were
  first read as ERR_CRC, ERR_ECC, ERR_WRONG_CFG, ERR_OVER, MAL_CRC, but
  that decode had the two registers swapped: INT_SRC0 (0x14) holds the
  errors and INT_SRC1 (0x1C) the frame events (pablo's register table,
  our driver's own clean-frame check, gs201's GPL map). So the bits are
  FRAMEEND, FRAMESTART, ERR_LOST_FE, ERR_LOST_FS, VRESOL_MISMATCH: a
  framing problem, not a corrupt link. It matches the old "ERR_FS/ERR_FE"
  note. The WDMA never reports a frame done.
- CMN_CTRL INTERLEAVE = 3 (omamobile's value), set on the running link,
  stalls the stream. Not yet tried from a stream start (patch 0111).
  LRTE_CONFIG (0x600) = 0x7fff (the HAL default; M8 leaves 0x7fff7fff) once
  read clean but did not repeat.

## The way forward

omamobile has the same GN1 streaming real frames on the Pixel 7 Pro
(gs201) with their own CSIS driver (linux-omamobile
`drivers/media/platform/samsung/gs201-csis/`), after a long run of fixes
(their device/cheetah/CAMERA-PLAN.md, CAM-M.5a to CAM-M.5l): C-PHY link in
octa mode, channels 1-3 parked on VC 15 because the GN1 sends phase data on
VC 1, LRTE handling, and sensor lines lengthened to stay under the WDMA's
~400 MB/s (`samsung,max-line-throughput = <360>`). Porting that driver's
link and WDMA handling to gs101 is the next step.

## Reproducing the data files

Google's data comes from the owner's factory image and is never committed:

    # camera HAL APEX and liblyric_hwl.so out of the factory zip
    # (vendor.img -> /apex/com.google.pixel.camera.hal.apex -> lib64)
    python3 extract-camera-data --hal liblyric_hwl.so -d out          # s5kgn1-main.bin, imx386-uw.bin
    python3 extract-camera-data --hal liblyric_hwl.so --sensor none \
        --phy-output out/gs101-dcphy.bin                              # DC-PHY tables

extract-camera-data is omamobile's (MIT); it finds the Pixel 6 HAL's
functions unchanged (sha256 e4a430a4... from CP3A.261005.002.A1). Needs
unicorn and pyelftools.

## On the bench phone now

- `s5kgn1-oma.ko` (omamobile's driver with the Pixel 6's enable-gpios and
  an optional vaux) in /usr/lib/modules/7.2.0-rc3/updates; M8's s5kgn1
  blacklisted in /etc/modprobe.d/wildos-gn1.conf.
- wboot_a's gs101-oriole.dtb: link-frequencies 931229968 on both GN1
  endpoints, firmware-name wildos/camera/s5kgn1-main.bin, vio/vdig/vana
  supplies, samsung,max-line-throughput 360. The original is
  gs101-oriole.dtb.pre-gn1.
- libcamera no longer lists the main camera (the driver reports GRBG, the
  receiver accepts RGGB only), which keeps the camera app off a black
  sensor.

## omamobile's gs201 driver against ours (2026-11-29)

Their driver (`gs201-csis.c`) and CAMERA-PLAN.md CAM-M to CAM-M.5l,
register by register for the GN1 link. Our values are as read on the
bench: CMN_CTRL 0x00204201, ISP_CONFIG_CH0 0x000020ac, CH1-3
0x000100fc/0x000200fc/0x000300fc, LRTE 0x7fff7fff, PHY_CMN 0x0000000f.

Applies to gs101 (same CSIS v5.4 link, same DMA common page):

| Register | omamobile (gs201) | ours | Evidence |
|---|---|---|---|
| CMN_CTRL INTERLEAVE (11:10) | 3 | 0 | RE2: stock 3; M.4 read 0x00204e01. At 0 the link gives channel 0 every packet (our IMX355's embedded line lands as line 0 for that reason) |
| ISP_CONFIG_CH1-3 | VC 15, DT 0x3f, RESOL 0 | VC 1/2/3 (reset), DT 0x3f, RESOL reset | 4.4: "on VC 1 a sensor's second stream cut channel 0 to 8 bits"; M.5b/5c: the GN1 sends full-width RAW10 phase lines on VC 1 |
| LRTE_CONFIG 0x600 | 0x7fff | 0x7fff7fff | M.5c: made no difference there |
| DMA QURGENT_EN 0xa0 | 3 | left | 5.1, written once; qurgent=0 changed nothing there (M.5k) |
| ACPM INT / MIF while the WDMA runs | 400 MHz / top level | not voted | their MIF note: at 1539 MHz pinned no main-camera capture landed, at the top every one did |
| WDMA error interrupts | LASTDATA, LASTADDR, OVERLAP, DROP unmasked and counted | LASTDATA, LASTADDR, DROP masked | their GN1 failure only showed as LASTADDR |
| DMA debug counters 0x100, 0x144/0x154 + 0x20 x ctx | on, logged | off | same offsets in our regs.h |
| Sensor line throughput | samsung,max-line-throughput 360 | already in the bench DTB | M.5l, the fix there |

Same on both already: CMN_CTRL lanes 2, DESKEW_LEVEL 2, C-PHY bit;
ISP_CONFIG_CH0 0x20ac; DBG_OPTION bit 23; PHY per-trio values (they read
back identical to ours, M.5k); EBUF bypassed; WDMA format packed RAW10
(their 7, our DT 0x4) and VRESOL = height; link soft reset first and
CSI_EN last.

Already ruled out here, so not ported: PHY_CMN data enables 0x1f; CAM
clock 533 or 664 MHz; octa pixel mode.

gs201 only, not ported: their SC_CON0-2 (0x408-0x410) "pass" value of 1
(on gs101 those are our per-context slot mux, 0 works for the D-PHY
cameras); sysreg 0x488 (gs101 needs our per-link enable bit, gs201
ignores it); DMA common 0x48 (on gs101 that is CFG_STRP3, CFG_CSIS1 is at
0x50); WDMA start value 0xf83 and wdma_late (ours enables after a clean
frame already); the shared-context owner logic; zumapro's CSIS core;
cached buffers; MIF through devfreq (ours is an ACPM clock).

Reading of the bench symptom: with INTERLEAVE 0 the VC 1 phase lines and
their frame syncs land in channel 0, which gives exactly the lost FS/FE
and height mismatch seen, and gs201 never saw it because it always ran
INTERLEAVE 3 with channels 1-3 parked.

## Test plan for patch 0111 (build/gn1/gs101_mipi_csis.ko)

All parameters are read at stream start, so each run below is: write the
parameters, start a capture, stop, read dmesg. Load:

    rmmod gs101_mipi_csis; insmod /path/gs101_mipi_csis.ko
    P=/sys/module/gs101_mipi_csis/parameters
    V=$(grep -l s5kgn1 /sys/class/video4linux/video*/name | head -1 | cut -d/ -f5)
    dmesg -C
    timeout 30 v4l2-ctl -d /dev/$V --set-fmt-video=width=2016,height=1136,pixelformat=pRAA \
        --stream-mmap --stream-count=8 --stream-to=/tmp/gn1.raw
    dmesg | grep -E 'link 0 on|clean frame|stop|dvfs'
    od -An -tx1 -j $((2520*600)) -N 32 /tmp/gn1.raw    # zeros or data

(libcamera does not list the GN1 now, so v4l2-ctl on the node; the
driver pushes the size to the sensor. pRAA is SRGGB10P, the DT's
packed format.)

New log lines: "link 0 on:" (the link and WDMA as programmed), "stop:
link INT_SRC0 ... | INT_SRC1 ..." (named the right way round), "stop:
link per channel FS FE LOST_FS LOST_FE VRESOL HRESOL; FRM_CNT a/b/c/d;
last packet", "stop: WDMA ctx 2 interrupts N, bits: bX xN".

0. Baseline, no parameters (same as before): expect INT_SRC1 FRAMEEND
   FRAMESTART ERR_LOST_FE ERR_LOST_FS VRESOL_MISMATCH; FRM_CNT on ch0 only;
   note the WDMA bit counts (0 interrupts means the WDMA saw no frame
   start at all). Also `echo 1 > $P/wdma_err_irq; echo 1 > $P/dma_debug`
   and repeat: LASTADDR (b15) or a VCNT/HDCNT that moves tells whether
   any data reaches the WDMA.
1. Without a rebuild, the same cause from the sensor side: the bench
   s5kgn1 driver takes `extra_regs`; `0x0b02=0` switches the GN1's phase
   stream off (CAM-M.5l). `echo 0x0b02=0 > /sys/module/s5kgn1/parameters/extra_regs`
   with no CSIS parameters: if LOST_FS/LOST_FE/VRESOL go and frames land,
   the diagnosis is confirmed. Clear it afterwards (`echo > ...`).
2. `echo 1 > $P/cphy_park_vc; echo 3 > $P/cphy_interleave`: expect
   ISP_CONFIG_CH1-3 0x000f20fc (VC 15) and CMN_CTRL 0x00204e01 in
   "link 0 on"; "clean frame after N frame(s)" rather than the 600 ms
   warning (with interleave set, the clean check ignores ERR_WRONG_CFG,
   which the parked VC 1 lines raise by design); INT_SRC1 FRAMEEND
   FRAMESTART only; INT_SRC0 ERR_WRONG_CFG (the VC 1 lines no channel
   takes, harmless); WDMA b4/b8 (ch0 frame start/end) about once a frame;
   non-zero buffers.
3. If 2 stalls (FRM_CNT stops): `echo 2 > $P/cphy_interleave` (VC only),
   park on. Then interleave 3 with park off, to see which of the two
   matters.
4. On top of the best of 2/3, one at a time: `echo 0x7fff > $P/cphy_lrte`;
   `echo 3 > $P/qurgent`; `echo 400000 > $P/int_dvfs_khz`;
   `echo 3172000 > $P/mif_dvfs_khz` (check the "dvfs:" line for the rate
   ACPM took). If frames land but stop part-way (b15 LASTADDR with
   wdma_err_irq=1), these and a lower samsung,max-line-throughput are the
   next lever, as on gs201.
5. Whatever works: re-run the IMX355 and IMX386 with the same parameters
   loaded. The C-PHY parameters only touch C-PHY links, but qurgent and
   the DVFS votes are global.

Undo: `rmmod gs101_mipi_csis` and load the shipped module.

## Results on the bench, 2026-11-29 afternoon

Patch 0111's module, 2016x1136, 8 frames per run:

- Baseline: as predicted, INT_SRC1 LOST_FS, LOST_FE, VRESOL; zero data.
- `0x0b02=0` on the sensor (phase stream off): lost-sync bits gone,
  confirming the diagnosis; then ERR_OVER and WDMA FIFO full (b12).
- `cphy_park_vc=1 cphy_interleave=3`: clean framing (FS/FE only), but
  ERR_OVER and WDMA FIFO full flood; no data.
- Adding `qurgent=3`: 53 of 1136 lines land.
- `cam_dvfs_cphy_khz=533000` (or 664000, 1066000) with park, interleave 3,
  qurgent 3, quad pixel mode, OTF input: all 8 frames, every line has
  data, INT_SRC0 only ERR_WRONG_CFG (the parked VC 1, expected), WDMA only
  frame start/end. Repeated, consistent. The C-PHY line burst (~1.6 GB/s)
  overran the WDMA at 400 MHz.
- Do not use: `int_dvfs_khz` or `mif_dvfs_khz` (any vote kills the link
  until a reboot, even 2730 MHz MIF), `dma_input_prl=1` (zero data), octa
  pixel mode (no overflow but less data).
- The first capture after loading the module sometimes comes back empty.
- Buffers are 4032 bytes a line (16-bit unpacked, dma_fmt 6), not packed.

Left: view a frame and check it is a real picture (pull.ps1 failed on the
.pgm), make park/interleave 3/qurgent 3/533 MHz the C-PHY defaults, fix the
GRBG vs RGGB format so libcamera lists the GN1, package the driver, data
file and DT changes, re-test the IMX355 and IMX386 with qurgent on.

## 2026-12-02: the 2026-11-29 result does not repeat

Patch 0114 (.wip) has the Bayer fix (libcamera now lists the GN1 as
camera 1) and the 2026-11-29 settings as defaults. On the phone, after a
reboot, with both that module and the 2026-11-29 one:

- cphy_profile 1 or 0 at the default settle: SOTSYNC0-2 errors, no
  frame starts. Settle 4 (profiles 0 and 1) or profile 2 at settle 0, 4
  or 7: clean FS/FE, then ERR_OVER and the WDMA FIFO full (b12 x300k),
  zero bytes written. That is the state before 533 MHz fixed it.
- The memory interface at its boot rate (screen on, perfd sets mif_khz
  0) changes nothing.
- The phone reset twice within minutes of those streams, with nothing
  in the journal. The last stop showed CHX_CTRL 0x1 (channel still
  enabled): suspect the WDMA writing on after stop. Do not stream the
  GN1 again until stop is proven to halt the WDMA.

Changed on the phone since 2026-11-29: gs101-power (patch 0113, 11 PMU
domains off, pd_off=Y) and 0112 in updates/. Next: A/B with
gs101_power not loaded (blacklist for one boot), then compare the CSIS
bus clock (Linux shows dout_cmu_csis_bus at 66.56 MHz).

### Stop, read through (2026-12-02 afternoon)

gs101_csis_stop_streaming cleared DMA_ENABLE and returned every buffer to
vb2 in the same breath. DMA_ENABLE only keeps the WDMA from starting the
next frame; a frame in progress (and with the FIFO full it never ends)
carries on writing to addresses vb2 has just freed. That fits resets with
an empty journal. Patch 0115 (not GN1-specific, so it ships on its own)
sets the context's DMA_ABORT_REQ at stop and waits up to 50 ms for the
channel's ACT_CTRL.ACTIVE_ENABLE to drop before anything is returned,
resetting the WDMA common block if it never does. Module built
(scratchpad csisbuild); next is a GN1 stream and stop with it loaded,
dynamic debug on, to see "WDMA aborted" and no reset.
