# Writes a boot and vendor_boot image to one slot of the Pixel 6 and,
# optionally, makes that slot active. It refuses anything else: the
# bootloader, modem, efs, persist and the other slot are never written, so
# the other slot (Android while bring-up lasts) still starts as before.
#
#   devices\google-oriole\flash-slot.ps1 -Slot b -Boot boot.img -VendorBoot vendor_boot.img [-Activate]
#
# Back to the other slot from bootloader mode (power + volume down):
#   fastboot --set-active=a; fastboot reboot
param(
    [Parameter(Mandatory)] [ValidateSet('a', 'b')] [string] $Slot,
    [Parameter(Mandatory)] [string] $Boot,
    [Parameter(Mandatory)] [string] $VendorBoot,
    [switch] $Activate,
    # The bootloader merges the board's overlay from dtbo onto whatever
    # device tree it boots; Google's overlay is for Google's kernel and
    # breaks a mainline one, so a mainline slot has its dtbo erased (as
    # Debian's Pixel 6 guide does). dtbo_a/b are in the partition backup.
    [switch] $EraseDtbo,
    [string] $Tools = "$env:USERPROFILE\platform-tools"
)
$ErrorActionPreference = 'Stop'
$fb = Join-Path $Tools 'fastboot.exe'
$adb = Join-Path $Tools 'adb.exe'

function Get-Var($name) {
    $out = & $fb getvar $name 2>&1 | Out-String
    if ($out -match "(?m)^$([regex]::Escape($name)):\s*(\S+)") { $Matches[1] } else { '' }
}

foreach ($f in $Boot, $VendorBoot) {
    if (-not (Test-Path $f)) { throw "missing $f" }
    if ((Get-Item $f).Length -gt 67108864) { throw "$f is larger than the 64 MiB partition" }
}

if ((& $adb devices) -match 'device$') { & $adb reboot bootloader }
for ($i = 0; $i -lt 30; $i++) { if (& $fb devices) { break }; Start-Sleep 2 }
if (-not (& $fb devices)) { throw 'phone not in bootloader mode' }

$product = Get-Var 'product'
$unlocked = Get-Var 'unlocked'
$current = Get-Var 'current-slot'
"product=$product unlocked=$unlocked current-slot=$current"
if ($product -ne 'oriole') { throw "this is '$product', not a Pixel 6 (oriole)" }
if ($unlocked -ne 'yes') { throw 'bootloader is locked; refusing' }
if ($current -eq $Slot -and -not $Activate) { "note: slot $Slot is the running slot" }

& $fb flash "boot_$Slot" $Boot
if ($LASTEXITCODE) { throw "flashing boot_$Slot failed" }
& $fb flash "vendor_boot_$Slot" $VendorBoot
if ($LASTEXITCODE) { throw "flashing vendor_boot_$Slot failed" }

if ($EraseDtbo) {
    & $fb erase "dtbo_$Slot"
    if ($LASTEXITCODE) { throw "erasing dtbo_$Slot failed" }
}

if ($Activate) {
    & $fb "--set-active=$Slot"
    if ($LASTEXITCODE) { throw "set-active $Slot failed" }
    & $fb reboot
    "slot $Slot active and rebooting. Back: power + volume down, then fastboot --set-active=$current; fastboot reboot"
}
