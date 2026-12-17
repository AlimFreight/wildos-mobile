cmake_minimum_required(VERSION 3.24)
project(wild-terminal VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
qt_standard_project_setup(REQUIRES 6.8)

# libvterm, linked in: it is not part of the platform, and Debian's
# libvterm-dev carries the static library (build-depends).
find_library(VTERM_STATIC NAMES libvterm.a REQUIRED)
find_path(VTERM_INCLUDE vterm.h REQUIRED)

# The engine: libvterm's screen with our scrollback, and the terminal it
# runs a program on. The tests use it without any of the interface.
add_library(terminal-engine STATIC src/termengine.cpp src/termpty.cpp)
target_include_directories(terminal-engine PUBLIC src ${VTERM_INCLUDE})
target_link_libraries(terminal-engine PUBLIC Qt6::Core ${VTERM_STATIC})

qt_add_executable(wild-terminal src/main.cpp src/app.h src/app.cpp)
set_source_files_properties(qml/Prefs.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/TermColours.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(wild-terminal
    URI WildTerminal
    VERSION 1.0
    SOURCES
        src/session.h src/session.cpp
        src/hostshell.h src/hostshell.cpp
        src/terminalview.h src/terminalview.cpp
    QML_FILES
        qml/Main.qml
        qml/Prefs.qml
        qml/TermColours.qml
        qml/SessionPage.qml
        qml/SessionTab.qml
        qml/SuggestionBar.qml
        qml/ExtraKeys.qml
        qml/TermKeyboard.qml
        qml/TermKey.qml
        qml/SnippetsSheet.qml
        qml/SessionsPage.qml
        qml/SettingsPage.qml
        qml/KnownHostsPage.qml
        qml/BoardRow.qml
        qml/SectionHead.qml
        qml/ChoiceSheet.qml
        qml/FormSheet.qml
        qml/Toast.qml
        qml/SelectionBar.qml
        qml/IconButton.qml
        qml/Diamond.qml
        qml/format.js
    RESOURCES icon.svg icons/arrow.svg icons/bell.svg icons/clock.svg icons/cursor.svg icons/folder.svg icons/key.svg icons/keyboard.svg icons/moon.svg icons/palette.svg icons/phone.svg icons/plus.svg icons/server.svg icons/shield.svg icons/sun.svg icons/terminal.svg icons/textsize.svg icons/vibrate.svg icons/volume.svg
)
target_link_libraries(wild-terminal PRIVATE terminal-engine Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick)
target_link_options(wild-terminal PRIVATE -Wl,--gc-sections -Wl,--as-needed)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(engine-test tests/engine_test.cpp)
    target_link_libraries(engine-test PRIVATE terminal-engine Qt6::Test)
    add_test(NAME engine COMMAND engine-test)
endif()

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-terminal RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(FILES data/bashrc DESTINATION share/terminal)
install(FILES data/zsh/.zshrc DESTINATION share/terminal/zsh)
install(FILES LICENSES/GPL-3.0-or-later.txt LICENSES/MIT-libvterm.txt CREDITS DESTINATION share/licenses)

# JetBrains Mono without ligatures (a terminal shows what was typed), from
# Debian's fonts-jetbrains-mono (build-depends), with Debian's statement of
# its licence and the licence text itself.
set(JBM /usr/share/fonts/truetype/jetbrains-mono)
foreach(face Regular Medium Bold)
    if(NOT EXISTS ${JBM}/JetBrainsMonoNL-${face}.ttf)
        message(FATAL_ERROR "JetBrains Mono is missing: install fonts-jetbrains-mono")
    endif()
    install(FILES ${JBM}/JetBrainsMonoNL-${face}.ttf DESTINATION share/terminal/fonts)
endforeach()
install(FILES /usr/share/doc/fonts-jetbrains-mono/copyright DESTINATION share/licenses
        RENAME JetBrainsMono-copyright.txt)
install(FILES /usr/share/common-licenses/Apache-2.0 DESTINATION share/licenses RENAME Apache-2.0.txt)
