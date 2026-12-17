# Pixel 6 NFC

Phone issue 6. Status 2026-11-25: researched with the phone away. The kernel
side is one config line (`kernel/gs101/wildos.config`, `CONFIG_NFC_ST_NCI_I2C=m`);
nothing is built or flashed yet. The on-phone test plan is below.

## The hardware

The chip is an **ST54J**: ST's combo part, an ST21NFC NCI controller plus an
embedded ST33 secure element in one package. The stock firmware files name it
(`/vendor/firmware/st54j_fw.bin`, `st54j_conf.bin` in
`inventory/firmware/files.tsv`) and so does stock dmesg (`st54spi spi14.0:
Power mode: ST54J Combo`). Three Linux-facing pieces:

| Part | Bus | Stock node | Stock driver |
|------|-----|------------|--------------|
| NFC controller | I2C 7 (`hsi2c@10960000`), address 0x08, 370 kHz | `/hsi2c@10960000/st21nfc@8`, `st,st21nfc` | `st21nfc.ko`, Google's misc char device (`/dev/st21nfc`), "version 2.0.1A" |
| ST54J's secure element | SPI 14 (`spi@10A20000`) | `/spi@10A20000/ese@0`, `st,st54spi` | `st54spi.ko` |
| Second secure element (ST33) | SPI 6 (`spi@10950000`) | `/spi@10950000/ese@0`, `st,st33spi` | `st33spi.ko` |

Stock NFC node, read from `inventory/kernel/fdt.dtb` (phandles resolved):

```
/hsi2c@10960000/st21nfc@8
    compatible = "st,st21nfc"; reg = <0x08>;
    interrupt-parent = <&gpa8>; interrupts = <0 0 0>;   /* gpa8-0, polarity set at runtime */
    irq-gpios    = <&gpa8 0 0>;                          /* NFC to AP interrupt */
    reset-gpios  = <&gpp24 2 0>;                         /* VEN, high = on */
    clkreq-gpios = <&gpp26 4 0>;                         /* NFC asks the AP for its reference clock */
    pidle-gpios  = <&gpp26 2 0>; st,pidle_active_low;    /* NFC tells the AP it is idle */
    clock-names = "nfc_ref_clk"; clocks = <&cmu 0x60f>; pmu_clk_pad = <0x3e80>;
    pinctrl-0 = <&nfc_rst (gpp24-2, pull-up in sleep)>, <&nfc_pidle (gpp26-2, pull-up)>;
```

The ST54J's own SE reset is `esereset-gpio = <&gpp26 3>` on the st54spi node.
Stock `power/gpio.txt` agrees while Android runs: gpio-57 (gpa8-0) `irq` input
IRQ, gpio-202 (gpp24-2) `reset` out high, gpio-210 (gpp26-2) `pidle` input
IRQ, gpio-211 (gpp26-3) `esereset` out low, gpio-212 (gpp26-4) `clkreq` input.
Stock dmesg shows the HAL setting the interrupt polarity high at start
(`ST21NFC_SET_POLARITY_HIGH`).

Userspace on Android: `android.hardware.nfc-service.st` loading
`nfc_nci.st21nfc.default.so` (ST's libnfc-nci HAL), `libstreset21.so`, and
Thales `secure_element@1.2-service-gto` for eSE1 and eSE2.

## What our kernel already has

Our kernel is M8's gs101-mainline tree (pinned in `kernel/gs101/kernel.conf`)
with nura's patches and config and ours. M8 has done the porting already:

- `gs101-pixel-common.dtsi` enables `hsi2c_7` at 370 kHz with `nfc@8`:
  `compatible = "st,st21nfc"`, interrupt gpa8-0 `IRQ_TYPE_LEVEL_HIGH`,
  `reset-gpios = <&gpp24 2 GPIO_ACTIVE_HIGH>`. No clock, clkreq or pidle, and
  deliberately no `ese-present`. Our built `build/kernel/gs101/gs101-oriole.dtb`
  carries it (`/soc@0/usi@109600c0/i2c@10960000/nfc@8`).
- `drivers/nfc/st-nci/i2c.c` matches `st,st21nfc`.
- `drivers/nfc/st-nci/se.c`: `st_nci_discover_se()` returns early when no SE
  is declared. Without that, the ST54J answers the HCI network init with
  proprietary notifications (0xe3e) the driver does not parse and
  `nfc_dev_up` times out.

M8's comment says that with only the reset line the chip talks NCI and lists
Felica, MIFARE, Jewel, ISO-DEP, NFC-DEP and ISO-15693, and that `dev_up`
completes and RF discovery starts. It does not claim a tag was read.

The one gap: nura's config (and so our built kernel, checked in the
`linux-image-7.2.0-rc3` .deb's config) has `CONFIG_NFC=m`, `CONFIG_NFC_NCI=m`
but `# CONFIG_NFC_ST_NCI_I2C is not set`. `nfc.ko` and `nci.ko` ship; no ST
driver does. `wildos.config` now asks for it; it selects `NFC_ST_NCI`. No
source patch is needed, so nothing goes in `patches-wildos/`.

## Route: mainline NFC subsystem

st-nci over I2C, the kernel NFC core, and neard (`neard`, `nfctool` from
`neard-tools`), not Google's st21nfc char driver plus ST's libnfc-nci.

- It is already in our tree and in the built device tree. The char driver
  route means porting `st21nfc.c` from Google's modules to 7.2 and then
  porting ST's libnfc-nci and HAL, which are Android code with no maintained
  Linux build.
- The NFC subsystem gives a standard netlink and D-Bus interface any Linux
  app can use, which is what a Wild OS NFC setting and apps should sit on.
- What it gives up: card emulation through the secure element (Google
  Wallet's payments live there and need Google's applets and Android), and
  ST's RF tuning done by the HAL at runtime. Reading and writing tags and
  host card emulation are plain NCI and stay.

## Firmware and configuration

No firmware loading from Linux, as long as Android has run on this phone:

- `st54j_fw.bin` is the controller firmware. Android's HAL compares its
  version with the chip's at start and flashes it when they differ; the chip
  keeps it in its own flash. Slot a still runs Android, so the chip carries
  the firmware of the phone's current build. st-nci only exposes
  `FWUPD_START/STOP` as vendor commands; it never flashes.
- `st54j_conf.bin` is the chip's parameter and RF configuration, applied by
  the same HAL path and also kept in the chip.
- `libnfc-hal-st.conf` and `libnfc-nci.conf` are settings for Android's NFC
  stack (poll timings, routing, which SE to use). The kernel's NCI core and
  neard set their own; nothing there is needed to read a tag.

So the chip should come up as Android left it. If it does not (see the
loader check below), boot Android once and let the HAL repair it; do not try
to flash it from Linux.

## Risks

1. **Reference clock.** Stock wires `clkreq` and a PMU clock-out pad
   (`pmu_clk_pad = 0x3e80`) for `nfc_ref_clk`. If the chip's configuration
   tells it to run its PLL from the AP's clock, NCI works (the controller
   runs on its own oscillator) but the RF field may not start or may be
   unstable. Test 4 watches `clkreq`. If the chip raises it while polling and
   no tag is found, the fix is a clock-out for gs101 (the PMU pad at
   0x3e80) given to the node, held on; that is new kernel work.
2. **Battery.** st-nci holds VEN high from probe; pidle is ignored. Measure
   the idle current with the adapter powered off against the module
   unloaded before NFC is on by default.
3. **Sleep.** Suspend is masked on this phone today. Stock pulls VEN up in
   sleep (`samsung,pin-pud-pdn = <3>` on gpp24-2); once suspend works, the
   node wants the same so the chip is not reset by sleep.

## Test plan (on the phone)

Root shell over the phone bridge. Run `unlock.ps1` after any reboot first. Have a known NDEF tag (an NTAG21x sticker written
with a URL from another phone) and a contactless bank card for ISO-DEP.

### 0. Get the driver on the phone

Laptop: build the kernel with the new config (`kernel/gs101/build.sh` in the
build container). The boot image does not need reflashing: the device tree
already has the node and the running kernel is the same 7.2.0-rc3 build with
only two more modules (`CONFIG_MODVERSIONS` is off; the vermagic matches).
Copy `st-nci.ko` and `st-nci_i2c.ko` out of the new .deb
(`usr/lib/modules/7.2.0-rc3/kernel/drivers/nfc/st-nci/`) to the same path on
the phone, then:

```sh
depmod -a
apt install neard neard-tools        # or copy the .debs if the phone is offline
```

The next full image picks the modules up from the .deb anyway.

### 1. Probe

```sh
modprobe st-nci_i2c                  # udev should already have, from of:N*T*Cst,st21nfc
dmesg | grep -iE 'nfc|nci|st_nci|ndlc'
ls /sys/class/nfc/                   # expect nfc0
cat /sys/kernel/debug/gpio | grep -E 'gpio-(57|202|210|212) '
```

Expect `NET: Registered PF_NFC protocol family`, no "Unable to get RESET
GPIO", and `nfc0`. **Stop** on an I2C error at address 0x08: check
`i2cdetect -l` for the bus at 10960000, then `i2cdetect -y N` shows `UU` at 08, and that hsi2c_7's other device (the
flash at 0x63) still works.

### 2. Power on

```sh
nfctool -l
nfctool -d nfc0 -1
nfctool -l
dmesg | tail -30
```

Expect `nfc0` powered with the protocols M8 saw (Felica MIFARE Jewel ISO-DEP
NFC-DEP, ISO-15693). **Loader check**: a timeout on power on, or a reset
notification asking for an update, means the chip is in its loader. Boot slot
a (Android) once, check NFC works there, come back.

### 3. Poll with nfctool

```sh
nfctool -d nfc0 -p                   # initiator; leave running
```

Move the tag slowly over the back; where oriole's antenna sits is not
recorded yet, so note where it reads. Expect a target found event with its protocol (MIFARE
or Jewel for NTAG/Type 2) and NFCID. Then the bank card: expect ISO-DEP.

### 4. Clock watch (only if step 3 finds nothing)

```sh
nfctool -d nfc0 -p &
for i in $(seq 20); do grep -E 'gpio-212 ' /sys/kernel/debug/gpio; sleep 0.5; done
```

`clkreq` (gpio-212) going high while polling and no tag found means risk 1:
the chip wants the AP's clock. Also check the field directly: hold another
phone's NFC to the Pixel; a phone in poll mode emits a field the other
reads as a reader. No field and no clkreq points at RF config instead; note
the NCI responses in dmesg (`echo 'module nci +p' > /sys/kernel/debug/dynamic_debug/control`).

### 5. Read a tag with neard

```sh
nfctool -d nfc0 -0                   # leave the adapter to neard
systemctl start neard
busctl set-property org.neard /org/neard/nfc0 org.neard.Adapter Powered b true
busctl call org.neard /org/neard/nfc0 org.neard.Adapter StartPollLoop s Initiator
# touch the tag
busctl tree org.neard
busctl introspect org.neard /org/neard/nfc0/tag0/record0
```

Expect `tag0` with `record0` whose `Type` is `URI` and `URI` the one written
on the tag. That is the issue 6 finish line for reading.

### 6. Afterwards

- Power off and unload: `nfctool -d nfc0 -0; modprobe -r st-nci_i2c st-nci`
  must leave no oops (st-nci's remove path is little used).
- Current draw: adapter off vs module unloaded (risk 2).
- Record the results in `docs/phone-issues.md` item 6.

## Next once tags read

- A Wild OS NFC switch in Settings over neard's `Powered`, and URI tags
  handed to the default handler.
- neard in the image (`device.yaml`) only after steps 1 to 5 pass, with
  polling tied to the screen being on, as Android does.
- Host card emulation and the secure elements stay out of scope.
