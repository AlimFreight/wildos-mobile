# wild-ui

The Wild OS app design language as a QML module, `Wild.Ui`. Every Wild OS
app (Settings, Store, the system apps) builds its screens from these pieces
so they match the design boards and each other. QML only; no C++ plugin.

Installed to `/usr/lib/<multiarch>/qt6/qml/Wild/Ui`. Depend on `wild-ui`
and write `import Wild.Ui`.

Board v3 replaced pills with rounded rectangles: controls, chips and fields 14, cards and grouped lists 22, banners 14; round buttons, switch knobs and swatches stay circles. Use the `Theme.radius*` values rather than `height / 2`.

Sizes are design points on the 390 wide canvas. Use `Theme.u(v)` for
sizes and `Theme.fs(v)` for text (it also applies the user's text size).
`AppWindow` keeps `Theme.screenWidth` in step with the window.

## Adding a component

Drop a new `Name.qml` into `Ui/`. The `qmldir` is generated at build time
from the files in the directory (`gen-qmldir.sh`); a file starting with
`pragma Singleton` is declared a singleton. Do not change the properties of
an existing component in a way that breaks callers; add new ones instead.

For running from the source tree, generate the qmldir once and point
`QML_IMPORT_PATH` at a directory holding `Wild/Ui` (a symlink to `Ui`):

```sh
sh packages/wild-ui/gen-qmldir.sh packages/wild-ui/Ui
mkdir -p /tmp/qml/Wild && ln -s "$PWD/packages/wild-ui/Ui" /tmp/qml/Wild/Ui
QML_IMPORT_PATH=/tmp/qml wild-settings
```

## Singletons

| Name | What |
|------|------|
| `Theme` | Colours, type scale, spacing, radii, sizes, motion. `u(v)`, `fs(v)`, `ms(v)`; `curve` is cubic-bezier(0.32, 0.72, 0, 1) for `Easing.Bezier`; `pushMs` 520, `moveMs` 560, `fadeMs` 380, `switchMs` 250. `reducedMotion` zeroes them all. `topInset` / `bottomInset` are set by AppWindow. |
| `Icons` | Line icon path data on the 24 grid, by name (`back`, `chevron`, `wifi`, `shield`, `camera`, `microphone`, `location`, `usb`, `restart`, `firewall`, `open`, `stop`, `trash`, `person`, `bell`, `battery`, `storage`, `link`, `torch`, `eyeOff`, `key`, `speaker`, `vibrate`, `sun`, `moon`, `text`, `lock`, `search`, `plus`, `check`, `close`, `download`, `info`, `globe`, `apps`, `warning` and more). The same icons ship as SVG in `icons/` (kebab-case names). |
| `Wallpapers` | Built-in wallpaper ids, names, file paths (`source(id)`) and the five "Colours from your wallpaper" for each (`palette(id)`). |

## App icons

`AppIcon { key: "messages"; size: Theme.u(60) }` draws a Wild OS app icon
from the Icons board: `look` is `dark` (the default), `tinted` (with
`tint`, a colour whose hue it takes), `colour` or `clear`; `shape` is
`rounded` (the default), `circle`, `squircle` or `natural`. Keys: phone,
messages, camera, photos, browser, mail, music, maps, clock, calendar,
calculator, notes, files, contacts, store, settings. `AppIconArt.js` has
the same art as SVG text (`svg()`, `url()`, `tileUrl()` for a blank tile to
put another app's own icon on), for code that needs it without an item.
The art is generated from the board by
`packages/wild-shell/tools/make-icon-art.py` into `AppIconArtData.js`.

## Window and pages

| Component | Properties | Notes |
|-----------|------------|-------|
| `AppWindow` | `initialPage` (Component), `previewChrome`, `reducedMotion`, `motionScale` (stretches every duration, for checking motion), `textScale`, `stack`; `push(page, props, immediate)`, `pop()` | Top-level window. Left-edge swipe and Escape go back. `previewChrome` draws the boards' status row and home indicator for screenshots outside the shell; never on a phone. |
| `PageStack` | `initialItem`, `depth`, `currentItem`, `busy`; `push(componentOrUrl, props, immediate)`, `pop()`, `popTo(page)`, `replaceAll(page, props)` | Push and pop exactly as Proto.dc.html: new page in from the right, old page to -30% and faded, 520 ms on the curve. |
| `Page` | `title`, `headerStyle` (`"title"`, `"nav"`, `"large"`, `"none"`), `showBack`, `headerTopPadding`, `bottomPadding`, `background`, `backdrop` (items behind, scrolling with the page), `overlay` (items over the page, not scrolled, such as a Sheet), `flickable`, `header`, `pageStack`; signal `back()` (pops by default) | Scrolling column. Children are full width; give them `anchors.left/right` with margins (16 for cards, 22 for headings). |
| `PageHeader` | `title`, `style`, `showBack`, `topPadding`; signal `back()` | 44 point round back button with a 24 point title (`title`), a 17 point label (`nav`, App info) or the 36 point page title (`large`, Settings home). |
| `SectionHeader` | `text`, `caps` | 15 point semibold sentence case, or 13 point uppercase with 0.04em tracking (`caps`). |
| `Gap` | `size` | Vertical space in design points. |
| `StatusBarPreview` | | The sample status row for previews. |

## Lists and controls

| Component | Properties | Notes |
|-----------|------------|-------|
| `ListGroup` | `padding` (16), `verticalPadding` (0); rows go inside | #17181b card, radius 22, 1 point #252729 border (set `border.color` to `Theme.border` for the App info look). Draws dividers between visible rows. |
| `ListRow` | `title`, `subtitle`, `value`, `icon` (Icons name), `iconPath` (path data, for an icon Icons lacks), `iconSource` (url), `iconStyle` (`"plain"`, `"circle"`, `"image"`, `"none"`), `iconColor`, `chevron`, `minHeight` (56), `verticalPadding`, `titleSize` (16), `titleWeight` (500), `titleColor`, `interactive`; trailing items go inside (for example a `Switch`); signal `clicked()` | Privacy rows: `minHeight: 66`, circle icons. App info rows: `iconStyle: "plain"`, `titleWeight: 400`. Settings home: `iconSource` pebbles, `minHeight: 64`, `titleSize: 17`. |
| `Switch` | `checked`, `busy`; signal `toggled(bool)` | 52 by 32, accent gradient when on. Emits only; bind `checked` to the real state. |
| `SegmentedControl` | `options` (list of `[value, label]`), `current`, `segmentHeight` (44); signal `picked(value)` | #1d1f22 track, radius 14, a sliding white segment with radius 10. |
| `Slider` | `from`, `to`, `value`, `stepSize`, `pressed`; signals `moved(value)`, `released(value)` | Sets its own `value` while dragged. |
| `Button` | `text`, `icon`, `style` (`"primary"`, `"secondary"`, `"destructive"`, `"light"`), `size` (`"large"` 56, `"medium"` 48, `"small"` 40), `busy`, `cornerRadius` (22 large, 14 medium, 16 small); signal `clicked()` | Rounded rectangle (board v3). Primary is the accent gradient with #141618 text. |
| `RoundButton` | `icon`, `size` (44), `iconSize`, `iconStroke`; signal `clicked()` | #1d1f21 circle with a #2f3033 border. |
| `SearchField` | `text`, `placeholder`, `input`; signal `accepted()` | 56 point field, radius 14, with the magnifier and a clear button. |
| `Chip` | `text`, `icon` (`"protected"` for the filled shield, or an Icons name), `iconColor`, `interactive`; signal `clicked()` | 44 point chip, radius 14 (Protected and up to date). |
| `Banner` | `title`, `body`, `tone` (`"protected"`, `"attention"`, `"info"`), `interactive`; signal `clicked()` | The status card (Your phone is protected). |
| `ActionTile` | `text`, `icon`, `destructive`; signal `clicked()` | 72 point tile; three in a row with 8 points between (App info). |
| `ChoiceTile` | `selected`, `label`, `tileHeight` (72), `labelSize`; preview goes inside; signal `clicked()` | Look, shape and clock face tiles with the #c58ee0 ring. |
| `Swatch` | `color`, `selected`, `ringSize` (52), `dotSize` (40), `label`; signal `clicked()` | Colour choice with a white ring. |
| `ToggleTile` | `text`, `icon`, `checked`, `checkedText`, `uncheckedText`; signal `toggled(bool)` | 52 point on/off tile (lock screen shortcuts). |
| `Sheet` | `open`, `dismissable`, `spacing`; content goes inside; signal `closed()` | Bottom sheet, #121316, 32 point top corners, grabber; rises on the curve, drag down to close. |
| `ConfirmSheet` | `open`, `title`, `body`, `confirmText`, `cancelText` ("Keep it"), `destructive`, `busy`; signals `confirmed()`, `cancelled()` | Dimmed bottom sheet asking before something that cannot be undone. Put it in `Page.overlay`. |

## Drawing

| Component | Properties | Notes |
|-----------|------------|-------|
| `Label` | `text`, `size` (design points), `weight` (400 to 700), `tracking` (em) | Albert Sans, scaled with `Theme.fs`. |
| `Icon` | `name` or `path`, `size` (24), `strokeWidth` (1.8), `color`, `filled` | Stroke icon from the boards. |
| `ShieldMark` | `size`, `color`, `tick` | The filled blue shield with a tick. |
| `AccentFill` | `radius`, `midStop`, colours | Rounded shape in the 135 degree accent gradient. |
| `Pressable` | `radius`, `washOpacity`, `feedback` | MouseArea with the shared press wash. |
| `Wallpaper` | `wallpaper` (style.conf id or path), `dimTop`, `dimBottom` | Wallpaper picture under the dimming gradient. |

## Android behaviour inside apps

Every Wild OS app gets these from Wild.Ui; do not build your own.

| Component | Properties | Notes |
|-----------|------------|-------|
| `Stretch` | `target` (a Flickable, ListView or GridView), `always` | The rubber band at the ends (iOS's, offset = (1 - 1 / (pull x 0.55 / size + 1)) x size): past the end the content follows the finger with growing resistance and springs back on the shared curve. Content that fits does not move at all, as on Android, unless `always` is set (pull to refresh does). `Page`, `ScrollList` and `ScrollGrid` have one built in. Put `Stretch { target: myList }` beside any other scrollable. |
| `ScrollList` | ListView, plus `refreshable`, `refreshing`; signal `refresh()` | Use for every scrolling list. |
| `ScrollGrid` | GridView, plus `refreshable`, `refreshing`; signal `refresh()` | Use for every scrolling grid. |
| `RefreshControl` | `target`, `refreshing`, `active`, `topOffset`; signal `refresh()` | Pull to refresh: a round #1d1f21 spinner with an accent arc comes down with the pull; letting go past the threshold emits `refresh()`; it turns until `refreshing` goes false, then shrinks away. Built into `Page` (`refreshable`, `refreshing`, `onRefresh`), `ScrollList` and `ScrollGrid`. |
| `TextField` | `text`, `placeholder`, `icon`, `echoMode`, `inputMethodHints`, `input`; signal `accepted()` | 56 high, radius 14, with touch selection. |
| `SelectableText` | TextEdit, plus `size`, `weight` | Read-only text people can select and copy. |
| `TextSelection` | `input` (a TextInput or TextEdit; defaults to its parent) | The touch selection layer: tap places the cursor, double-tap selects the word, long-press selects the word (or offers Paste in an empty field) with draggable handles, a magnifier while dragging and a Cut / Copy / Paste / Select all toolbar. Built into `TextField`, `SelectableText` and `SearchField`; put one inside any other text input. |
| `BackHandlers` (singleton) | `add(owner, fn)`, `remove(owner)`, `handle()` | Back closes the newest open thing first. `Sheet` (when `dismissable`), `ConfirmSheet` and text selection register themselves; add your own popups. A handler that returns `false` passes Back on. |

`AppWindow` takes Back (Qt::Key_Back, sent by the compositor for the system back gesture, and Esc): first `BackHandlers`, then the page (`Page.back()`, which pops unless the page handles it), and on the first page it closes the app (`closeOnRootBack`, signal `rootBack()`).

`Trace` (singleton) logs each of these as `wild.ui.trace` lines when `QT_LOGGING_RULES=wild.ui.trace.info=true`, for tests/emu/in-app.py.
