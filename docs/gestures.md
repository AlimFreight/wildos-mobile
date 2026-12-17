# Gestures

Wild OS follows Android's gesture navigation (Pixel, Android 14 and 15),
because that is the muscle memory most people bring. Where Android offers a
choice, Wild OS takes the Pixel default. Every gesture follows the finger
from the first pixel, can be caught mid-way, and settles on the shell curve.
Haptics follow the OnePlus 6T on OxygenOS 11, measured 2026-11-25 from its
vibrator HAL log: a single short pulse (10 ms there) when the back arrow
arms, on every long press (icon, home, quick settings tile, notification)
and on keyboard keys. Swiping home, pausing for recent apps, swiping along
the bar, pulling the shade, opening All apps, swiping a recent app or a
notification away, tapping a tile and the volume keys are all silent.

Each gesture has a test in tests/emu.

## Navigation

| Gesture | Result | Owner |
|---|---|---|
| Swipe up from the bottom edge | Home; the live app shrinks into its icon | shell |
| Swipe up and pause, or hold the home bar | Recent apps: the pause ticks and arms them while the window stays under the finger; letting go opens them, unless the finger flicks on up, which goes home. Their backdrop is there at once as the window flies into its card | shell |
| Swipe sideways along the home bar | Previous or next recent app, the live windows sliding across | shell |
| Swipe in from the left or right edge, anywhere | Back: an arrow pill stretches from the edge; past the threshold it ticks and letting go sends Back. Predictive back shows the destination behind the shrinking window where the app reports it | compositor + shell |
| Swipe up on home | All apps | shell |
| Pull down from anywhere along the top | Notifications with the first-pull controls | shell |
| Pull down again, or a two-finger pull from the top | Full controls (two-finger: 6T to verify; the emulator tests it through TestHooks) | shell |
| Pull down anywhere on the home screen | Notifications, as from the top | shell |
| Swipe up on the pull-down | Collapse the controls, then close | shell |

Back reaches apps as the standard Back key (XF86Back, Qt::Key_Back). Wild OS
apps handle it in Wild.Ui (page stack pop, sheet close). When the window has
an open popup or is a dialog the compositor sends Escape instead, which every
toolkit treats as close (D66).

## Buttons

| Gesture | Result | Owner |
|---|---|---|
| Power | Screen off and lock (at once, or after the grace period with Power button locks instantly off), or wake. Closes the power menu. During an incoming call: silences the ring, then declines | shell |
| Hold power | Power menu, the moment the hold reaches 500 ms (H4): Power off, Restart, Lockdown, Emergency. Holding Restart offers safe mode | shell |
| Double-press power | Camera, from anywhere, including locked (camera runs over the lock screen; the gallery stays locked) | shell |
| Power + volume down | Screenshot: flash, thumbnail in the corner with Share, Edit, Delete; saved to Pictures/Screenshots | shell + compositor |
| Volume keys | Volume bar (the compact one over the PIN pad). Held: a step every 80 ms after 400 ms. Screen off: media volume only while something plays, otherwise nothing. Ignored under the power menu. Silences a ringing call. With the camera in front: the shutter | shell |
| Hold power 12 s | Forced restart below the shell, so it works with the shell frozen (the PMIC reset timer on the 6T, to verify there; the emulator has none) | kernel |

## Screen

| Gesture | Result | Owner |
|---|---|---|
| Tap with the screen off | Wake to the lock screen (Tap to wake): the touch driver reports KEY_WAKEUP; never unlocks, and the tap reaches nothing | kernel + shell |
| Double-tap with the screen off | Wake to the lock screen (needs the touchscreen to report taps while the panel is off; on hardware that cannot, the setting is hidden) | compositor + kernel |
| Double-tap empty space on home or the lock screen | Screen off | shell |
| Turn the phone with rotation locked | A small rotate button appears in the corner for a few seconds (verified on the Pixel 6; the emulator tests it through TestHooks) | shell |
| Turn the phone with rotation on | The app in front turns with it, the old frame turning out as the new one turns in. Home, the lock screen and the panels never turn, nor does an app whose desktop file says `X-WildOS-Orientation=portrait` (Camera), as Android's screenOrientation | shell + compositor |

## Home: arranging apps (measured on a OnePlus 6T, OxygenOS 11 launcher, 2026-11-25)

How Android's launcher arranges home, from drags driven over adb with the
screen captured mid-drag. Wild OS home follows it.

| What | Android |
|---|---|
| Grid | A fixed grid over the whole page, from under the status bar to the page dots: 5 columns by 5 rows of 202 x 353 px cells on the 6T. Every cell exists whether anything is in it or not |
| Widgets | Sit in the same grid and take a block of cells (the search bar 5 x 1, the clock widget 2 x 1) |
| Dock | A separate row of fixed cells under the page dots (5 on the 6T), the same on every page. A cell an app leaves stays empty; nothing re-centres |
| Picking up | A long press lifts the icon. The page shrinks to a card in the middle (about 0.75), the pages either side peek in, page dots show and "Remove" appears at the top. The dock stays full size |
| While dragging | The icon floats freely under the finger. A faint outline in the icon's shape marks the cell it will land in: always the cell nearest the finger, in the page or the dock |
| Over an occupied cell | The app there slides at once to the nearest free cell (Play Store moved one cell right when Phone was held over it); it does not swap with the dragged app's old place |
| Dropping | The icon settles into the outlined cell. Gaps stay gaps: nothing packs towards the top or the left |
| Into the dock | Same as the page: the outline shows in the dock cell and the icon lands there |

## Notifications

| Gesture | Result | Owner |
|---|---|---|
| Swipe a notification sideways | Dismiss (a group dismisses whole) | shell |
| Swipe part way and let go | Reveals Snooze and Settings for that app | shell |
| Drag down on a notification or group | Expand it; drag up to collapse | shell |
| Long-press a notification | That app's notification settings | shell |

## Recent apps

| Gesture | Result | Owner |
|---|---|---|
| Flick a card up | Close the app | shell |
| Swipe sideways | Move through the cards | shell |
| Long-press a card | App info, Close | shell |
| Tap a card | Open it, the live window growing to full screen | shell |

## Inside apps (Wild.Ui, so every Wild OS app behaves the same)

| Gesture | Result |
|---|---|
| Scroll past the end of a list | Android's stretch overscroll, springing back |
| Pull down at the top of a refreshable list | Pull to refresh |
| Long-press text | Select the word with handles and a magnifier; a toolbar with Cut, Copy, Paste, Select all |
| Double-tap text | Select the word |

## Keyboard

| Gesture | Result |
|---|---|
| Swipe along the space bar | Move the cursor |
| Swipe left from backspace | Select words to delete; letting go deletes them |
| Swipe across the letters | Swipe typing, with suggestions |
| Hold a letter | Accents |

## Camera, as on the OnePlus 6T

Studied on the 6T's OnePlus Camera 3.14.40 (OxygenOS) on 2026-11-25. The
Camera board sets the look; where it says nothing, Wild OS's camera copies
the 6T.

| Gesture or control | OnePlus 6T | Wild OS |
|---|---|---|
| Swipe left or right on the viewfinder | Next or previous mode | Same |
| Swipe up on the viewfinder, or the chevron over the modes | A grid of every mode, three to a row, with Settings | Same: Video, Photo, Portrait, Scan, Settings |
| Tap the viewfinder | Focus brackets, an exposure slider with a sun, a lock for focus and exposure | Focus square and the sun slider (board); a new tap sets exposure back to 0 |
| Drag the sun | Brighter or darker | Same (on the Pixel 6 through libcamera's ExposureValue) |
| Zoom chip | Tap toggles 1x and 2x; pinch zooms in between and the chip shows the value | The board's chips; between steps the chip shows the zoom as it is |
| Timer | Off, 3, 5, 10 s | Same |
| Video top bar | Resolution and torch in place of timer and aspect | The video size in place of the timer |
| While recording | Red dot and time, pause on the left, stop in the middle, a photo button on the right, modes hidden | Same |
| Settings | General: Custom modes, Manual HDR control, Smart Content Detection, Store location data, Shutter sound, Quick capture, Grid (none, 3 x 3, 4 x 4, golden ratio), Shot on OnePlus watermark. Selfie: Mirrored photo. Nightscape: Tripod long exposure. Pro: Histogram, Horizontal reference line. Other: About | General: Custom modes, Smart Content Detection (codes only), Shutter sound, Quick capture, Grid. Selfie: Mirrored photo. Video size, volume keys, About. No location (Wild OS never saves it), no watermark; HDR, Nightscape and Pro wait for manual exposure in the software ISP |
| Modes | Video, Photo, Portrait, Nightscape, Pro (ISO, white balance, shutter, focus, exposure, histogram, RAW), Time-lapse, Panorama, Slow motion | Video, Photo, Portrait (says it needs a depth camera), Scan |

Top bars on the 6T: Photo has timer, aspect ratio (4:3, full, 1:1) and
flash (off, auto, on); Video has resolution (1080p, 1080p 60, 4K, 4K 60)
and torch. Wild OS follows the Camera board there: flash, the location chip
and timer in Photo, video size in Video. Flash on the Pixel 6 lights the
torch LED through the burst.

Not built yet: Pro, Nightscape, time-lapse, panorama, slow motion, the
aspect ratio choice (4:3, full, 1:1), the front camera's screen flash, burst
on a long press, and focus on the Pixel 6 (its working cameras are fixed
focus). The software ISP takes no manual exposure or white balance yet,
which Pro needs.
