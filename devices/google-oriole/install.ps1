# Installs Wild OS on the Pixel 6 from a build (tools/build.sh -d
# google-oriole image): U-Boot for each slot in boot_a and boot_b, the
# A/B layout with the release in slot a in userdata, and slot a active.
# Stock Android's vendor_boot and dtbo stay, which U-Boot needs (it takes
# the bootloader's memory carve-outs from them). Nothing else is written:
# not the bootloader, modem, efs or persist. Android comes back with
# restore-stock.ps1.
#
#   devices\google-oriole\install.ps1 -Build C:\...\build\oriole [-Tools ...]
param(
    [Parameter(Mandatory)] [string] $Build,
    # vbmeta.img from the factory image (inside image-oriole-*.zip): flashed
    # to both slots with verification off, or the bootloader refuses U-Boot
    # in boot_a/boot_b, its hash not being the one vbmeta lists.
    [Parameter(Mandatory)] [string] $Vbmeta,
    [string] $Tools = "$env:USERPROFILE\platform-tools"
)
$ErrorActionPreference = 'Stop'
$fb = Join-Path $Tools 'fastboot.exe'
$adb = Join-Path $Tools 'adb.exe'

$ubootA = Join-Path $Build 'u-boot\u-boot-a.img'
$ubootB = Join-Path $Build 'u-boot\u-boot-b.img'
$userdata = Join-Path $Build 'wildos-mobile-google-oriole.userdata.simg'
foreach ($f in $ubootA, $ubootB, $userdata) { if (-not (Test-Path $f)) { throw "missing $f" } }

function Get-Var($name) {
    $out = & $fb getvar $name 2>&1 | Out-String
    if ($out -match "(?m)^$([regex]::Escape($name)):\s*(\S+)") { $Matches[1] } else { '' }
}

if ((& $adb devices) -match 'device$') { & $adb reboot bootloader }
for ($i = 0; $i -lt 60; $i++) { if (& $fb devices) { break }; Start-Sleep 2 }
if (-not (& $fb devices)) { throw 'phone not in bootloader mode (power + volume down)' }
if ((Get-Var 'product') -ne 'oriole') { throw 'not a Pixel 6 (oriole)' }
if ((Get-Var 'unlocked') -ne 'yes') { throw 'bootloader is locked' }

foreach ($s in 'a', 'b') {
    & $fb --disable-verity --disable-verification flash "vbmeta_$s" $Vbmeta
    if ($LASTEXITCODE) { throw "vbmeta_$s failed" }
}
& $fb flash boot_a $ubootA; if ($LASTEXITCODE) { throw 'boot_a failed' }
& $fb flash boot_b $ubootB; if ($LASTEXITCODE) { throw 'boot_b failed' }
# The whole of userdata: about 7 minutes, most of it the bootloader
# writing the empty space.
& $fb flash userdata $userdata; if ($LASTEXITCODE) { throw 'userdata failed' }
& $fb --set-active=a; if ($LASTEXITCODE) { throw 'set-active failed' }
& $fb reboot
'Wild OS installed in slot a; the phone is starting it'
