# Added to buffybox's tree by debian/rules. Uses only the shared display,
# input, terminal and logging code; none of unl0kr's own UI.
wild_unlock_shared = files(
    '../shared/backends.c',
    '../shared/cursor/cursor.c',
    '../shared/display.c',
    '../shared/fonts/font_32.c',
    '../shared/force_feedback.c',
    '../shared/indev.c',
    '../shared/log.c',
    '../shared/terminal.c',
)

executable('wild-unlock',
    include_directories: common_include_dirs,
    sources: files('main.c') + wild_unlock_shared + lvgl_sources,
    dependencies: [common_dependencies, depxkbcommon, dependency('libdrm'),
                   meson.get_compiler('c').find_library('m', required: false)],
    c_args: [
        '-DLV_USE_LINUX_FBDEV=1',
        '-DLV_USE_LINUX_DRM=1',
        '-DLV_USE_SDL=0',
        '-DWILD_UNLOCK_DATADIR="/usr/share/wild-unlock"',
        '-DWILD_BOOT_DATADIR="/usr/share/wildos/boot"',
    ],
    install: false,
)
