# Pixel 6 camera

Where the camera stands on oriole and why Camera shows no picture. The
on-phone check is `probe.sh` in this directory (run as root; results land in
`/tmp/camprobe-<time>.tar.gz`).

## The short answer

The kernel and libcamera side already works: on 2026-11-23 `cam` listed all
three cameras and the front one streamed at 30 fps (commit de8764c). What
fails is the step between libcamera and wild-camera. wild-camera does not use
libcamera at all. It uses Qt Multimedia (`MediaDevices`, `Camera`), and on
Debian that is Qt's FFmpeg backend, which opens `/dev/video*` directly. Those
nodes only offer raw Bayer, Qt drops every node without a format it knows, so
`videoInputs` is empty and Camera says there is no camera.

`image/rootfs.yaml` installs `libcamera-v4l2` on the assumption that it
"serves" V4L2 apps, but that package is only the `v4l2-compat.so` preload
library. Nothing in the image preloads it (`libcamerify` is never used), so it
does nothing for wild-camera.

## What /dev/video0 to 2 are

Not lwis and not sensor subdevs. They are the capture nodes of our own
mainline CSIS driver, `drivers/media/platform/samsung/gs101-mipi-csis.c` in
M8's gs101-mainline tree (pinned in `kernel/gs101/kernel.conf`). Stock Android
instead exposes the camera as lwis character devices (`/dev/lwis-csi`,
`/dev/lwis-g3aa`, `/dev/lwis-gdc0` and so on in `inventory/storage/dev.txt`)
driven from user space by Google's HAL; none of that is in our kernel.

Each CSIS link is its own DT node (`google,gs101-mipi-csis`) and its own media
device, with a three entity graph:

```
sensor subdev (imx355 / imx386 / s5kgn1)  ->  gs101-csis (VID_IF_BRIDGE subdev)  ->  video node
```

| DT node | Link | Sensor | Video node name |
|---|---|---|---|
| `mipi-csis@1a480000` (csis0) | link4, WDMA ctx 0 | IMX355 front | `gs101-csis imx355 ...` |
| `mipi-csis@1a450000` (csis2) | link1, WDMA ctx 1 | IMX386 ultra-wide | `gs101-csis imx386 ...` |
| `mipi-csis@1a440000` (csis1) | link0, WDMA ctx 2 | S5KGN1 main | `gs101-csis s5kgn1 ...` |

Which `/dev/videoN` is which depends on probe order; `/sys/class/video4linux/videoN/name`
says (the probe prints it).

The video node writes the sensor's frames straight to memory through the CSIS
write-DMA, with no ISP, PDP or 3AA in the path. Formats:

- index 0: `RG10` (SRGGB10, 16 bits per pixel, LSB aligned; `GB10` when the
  sensor sends an odd number of leading lines). Enumerated with a media bus
  code filter for libcamera (`V4L2_CAP_IO_MC`).
- index 1: 8-bit `BA81`/`GBRG`, kept for plain V4L2 users such as motion.

## Can plain V4L2 pull raw frames?

Yes, for the two Sony sensors. A plain `S_FMT` on the video node is pushed to
the sensor by the driver (`gs101_csis_set_sensor_size`), so no `media-ctl`
setup is needed first:

```
v4l2-ctl -d /dev/videoN --set-fmt-video=width=1640,height=1232,pixelformat=RG10 \
    --stream-mmap --stream-count=8 --stream-to=/tmp/raw.bin
```

The GN1 does not: its C-PHY link gives CSIS ERR_FS/ERR_FE and all-zero
buffers (pixel6-mainline-nura `oriole-camera.modprobe`, HARDWARE.md).

Only one link can feed the WDMA at a time (`sysreg_slot`, default 0, in the
CSIS driver), so stream one camera at a time.

## Sensor controls

All three sensor drivers have the controls libcamera's simple pipeline and
software ISP need: `EXPOSURE`, `ANALOGUE_GAIN`, `VBLANK`, `HBLANK`,
`PIXEL_RATE`, `LINK_FREQ`, `HFLIP`/`VFLIP`, `TEST_PATTERN` (and
`DIGITAL_GAIN` on IMX355 and IMX386). No focus control: the lens actuators
(AK7377 and the others stock drives through lwis) have no mainline driver, so
every camera is fixed focus for now.

## Route

The libcamera simple pipeline with the GPU software ISP is the right base, and
it is already built and on the phone: `packages/libcamera` is libcamera 0.7.2
with pixel6-mainline-nura's gs101 patches (`gs101-mipi-csis` in the simple
pipeline's device list, 16-bit Bayer imported to the GPU as GR88, the IMX386
helper, tuning files). Google's ISP is not worth chasing: it is lwis plus a
closed user-space HAL, with no V4L2 interface to build on.

What is left is getting wild-camera onto libcamera, in order of effort:

1. **libcamerify** (no rebuild). Launch with `libcamerify wild-camera`. The
   compat layer answers Qt's V4L2 calls on the same `/dev/videoN` nodes with
   libcamera's processed output (XRGB8888 and friends from the software
   ISP), which are in Qt's format table. Test this first. Watch for red and
   blue swapped (libcamera's DRM fourcc against Qt's V4L2 naming) and for
   Qt's mmap or DMABUF path disagreeing with the compat layer.
2. **Qt's GStreamer backend** (`QT_MEDIA_BACKEND=gstreamer`). Qt enumerates
   cameras through the GStreamer device monitor, which the
   `gstreamer1.0-libcamera` package we already build feeds, and opens them
   with `libcamerasrc`. Needs Qt's GStreamer multimedia plugin installed
   (the probe lists `qt6/plugins/multimedia/`). This also gives the camera's
   front or back position, which the FFmpeg backend never sets.
3. **libcamera in wild-camera itself** (the real fix). A small libcamera
   source in C++ feeding a `QVideoSink`, with the viewfinder and a full
   resolution still stream, manual exposure and gain through libcamera
   controls, and `Location` for the front and back switch. This is what
   Snapshot and Megapixels do on other Linux phones, and it avoids both a
   preload hack and Qt's V4L2 shortcuts.

1 or 2 gets a picture on screen today; 3 is the version to ship.

## Other things to fix on the way

- **Blacklist the GN1** as pixel6-mainline-nura does (`blacklist s5kgn1` in a
  modprobe.d file in the device overlay). It is not blacklisted here, so
  libcamera offers a back camera that delivers black frames, and apps open
  the first back camera by default. Unblacklist when the C-PHY link works.
- **The app sandbox's camera** (`packages/wild-apps/src/sandbox.cpp`, op
  `camera`) hands sandboxed apps a raw fd to `/dev/video0`, and Chat's
  `camera.cpp` expects YUYV or MJPEG. On oriole that node is raw Bayer from
  whichever sensor probed first, so Chat's camera cannot work either. It
  needs a libcamera backed broker (frames over a pipe or a PipeWire stream)
  rather than a device fd.
- **Preview speed and colour**: nura reports choppy preview and colours off
  (no colour calibration). IMX355 at 3280x2464 through the GPU debayer is
  heavy; the viewfinder should ask for the 1640x1232 binned mode and only use
  the full mode for stills.
- **Rotation**: the sensors are mounted rotated (`rotation = <90>` in the
  DT). libcamera reports it; the app has to rotate the preview and the saved
  photo.

## Measured on the phone, 2026-11-25

- All three cameras are listed by `cam -l`. The front (IMX355) and
  ultra-wide (IMX386) capture 30 frames a second through libcamera.
- The raw path is sound: the IMX355's colour bar test pattern arrives as
  exact 0 and 1023 bars, and the camera PMIC (SLG51000) reports the front's
  analogue rail in regulation at 2.8 V while it streams.
- **The GPU software ISP never adjusts exposure.** With libcamera's default
  (EGL) ISP the auto-exposure runs once, on the first frame, and never
  again: 200 frames all at exposure 1373 and gain 1x, a near black picture.
  With `LIBCAMERA_SOFTISP_MODE=cpu` it runs every few frames (50 times in
  200 frames) and climbs to full exposure and 8x gain, and the picture
  shows the scene. The CPU ISP manages 15 fps at the full 8 MP; a binned
  viewfinder size should bring it back to 30. Either fix the GPU path's
  statistics or ship the CPU mode for the viewfinder.
- Even settled, a medium lit room is dim at 33 ms and 8x: the soft AGC
  steps only 6% at a time and its gain ceiling is 16x. Check against stock
  Android's exposure for the same scene before blaming the sensor.
- `cam` takes `-C` and `-F` values only attached (`-C30`); probe.sh had
  `-C 30` and so captured nothing.

## On the phone

```
sudo bash probe.sh            # front and ultra-wide only
sudo bash probe.sh --with-gn1 # also tries the main sensor
```

Read `summary.txt` in the tarball first. What each result means:

| Result | Meaning |
|---|---|
| A node has non-zero raw bytes | Sensor, link and CSIS DMA work for it |
| All-zero raw file | Dead link (expected for the GN1) |
| `cam -l` lists the camera and `cam N` gets 30 frames | libcamera and the software ISP work |
| Formats under libcamerify include `XR24`/`XB24`/`AR24` | Route 1 should give wild-camera a picture |
| `gst libcamerasrc` ends with exit 0 | Route 2's pipeline works |
| No `ffmpeg` and `gstreamer` plugins in the Qt list | Route 2 needs the Qt GStreamer plugin package |

Then try wild-camera itself from the phone bridge, in the user session:

```
QT_LOGGING_RULES='qt.multimedia*=true' libcamerify wild-camera
QT_LOGGING_RULES='qt.multimedia*=true' QT_MEDIA_BACKEND=gstreamer wild-camera
```

Whichever shows a picture goes into `org.wildos.Camera.desktop` and the shell's
launch in `packages/wild-shell/src/power.cpp` as a stopgap until route 3.
