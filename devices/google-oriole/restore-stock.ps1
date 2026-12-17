# Puts stock Android back on the Pixel 6 from an unpacked Google factory
# image (developers.google.com/android/images), the way its flash-all does,
# with two checks flash-all lacks: the phone must be an oriole, and the
# image's bootloader must not be older than the phone's (Pixel 6
# bootloaders have anti-rollback; an older one can brick it). Wipes user
# data. The bootloader stays unlocked: relock only once the phone runs a
# complete, unmodified factory image, and never with Wild OS on it.
#
#   devices\google-oriole\restore-stock.ps1 -Factory C:\...\oriole-cp3a.261005.002.a1 [-BothSlots]
#
# -BothSlots also writes the image's bootloader and radio to the inactive
# slot, so neither slot is left with an older bootloader after an A/B
# fallback.
param(
    [Parameter(Mandatory)] [string] $Factory,
    [switch] $BothSlots,
    [string] $Tools = "$env:USERPROFILE\platform-tools"
)
$ErrorActionPreference = 'Stop'
$fb = Join-Path $Tools 'fastboot.exe'
$adb = Join-Path $Tools 'adb.exe'

function Get-Var($name) {
    $out = & $fb getvar $name 2>&1 | Out-String
    if ($out -match "(?m)^$([regex]::Escape($name)):\s*(\S+)") { $Matches[1] } else { '' }
}
function Wait-Fastboot {
    for ($i = 0; $i -lt 60; $i++) { if (& $fb devices) { return }; Start-Sleep 2 }
    throw 'phone did not come back to bootloader mode'
}

$bl = Get-ChildItem $Factory -Filter 'bootloader-oriole-*.img' | Select-Object -First 1
$radio = Get-ChildItem $Factory -Filter 'radio-oriole-*.img' | Select-Object -First 1
$image = Get-ChildItem $Factory -Filter 'image-oriole-*.zip' | Select-Object -First 1
if (-not ($bl -and $radio -and $image)) { throw "not an unpacked oriole factory image: $Factory" }
$newBl = $bl.BaseName -replace '^bootloader-oriole-', ''

if ((& $adb devices) -match 'device$') { & $adb reboot bootloader }
Wait-Fastboot
if ((Get-Var 'product') -ne 'oriole') { throw 'not a Pixel 6 (oriole)' }
$curBl = Get-Var 'version-bootloader'
"phone bootloader $curBl, image bootloader $newBl"
# slider-17.0-15681480: the build number after the last dash orders them.
$curN = [long]($curBl -replace '.*-', ''); $newN = [long]($newBl -replace '.*-', '')
if ($newN -lt $curN) { throw "the image's bootloader ($newBl) is older than the phone's ($curBl); refusing (anti-rollback)" }

Push-Location $Factory
try {
    $slots = if ($BothSlots) { @('', '--slot=other') } else { @('') }
    foreach ($s in $slots) {
        & $fb $s flash bootloader $bl.Name; if ($LASTEXITCODE) { throw 'bootloader flash failed' }
        & $fb reboot-bootloader; Start-Sleep 5; Wait-Fastboot
        & $fb $s flash radio $radio.Name; if ($LASTEXITCODE) { throw 'radio flash failed' }
        & $fb reboot-bootloader; Start-Sleep 5; Wait-Fastboot
    }
    & $fb erase avb_custom_key
    & $fb -w update $image.Name
    if ($LASTEXITCODE) { throw 'system flash failed' }
} finally { Pop-Location }
'stock Android restored; the phone is rebooting into setup'
