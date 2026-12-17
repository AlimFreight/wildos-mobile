cmake_minimum_required(VERSION 3.24)
project(wild-keyboard VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick DBus WaylandClient)
find_package(LayerShellQt REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-keyboard
    src/main.cpp
    src/inputmethod.cpp src/inputmethod.h
    src/predictor.cpp src/predictor.h
    src/swipe.cpp
    src/clipboard.cpp src/clipboard.h
    src/emojiglyph.cpp src/emojiglyph.h
    src/service.cpp src/service.h
)

qt6_generate_wayland_protocol_client_sources(wild-keyboard FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/protocols/input-method-unstable-v2.xml
    ${CMAKE_CURRENT_SOURCE_DIR}/protocols/virtual-keyboard-unstable-v1.xml
    ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-data-control-unstable-v1.xml
)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml qml/*.js)
set_source_files_properties(qml/KeyColours.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(wild-keyboard
    URI WildKeyboard
    VERSION 1.0
    QML_FILES ${QML_FILES}
)

target_compile_definitions(wild-keyboard PRIVATE
    WILD_KEYBOARD_DATADIR="${CMAKE_INSTALL_FULL_DATADIR}/wild-keyboard")

target_link_libraries(wild-keyboard PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus
    Qt6::WaylandClient
    LayerShellQt::Interface
    PkgConfig::XKB
)

install(TARGETS wild-keyboard RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/en-GB.words data/en-GB.pairs data/en-US.words data/en-US.pairs data/blocked.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/wild-keyboard)
install(FILES data/org.wildos.Keyboard.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/wild-keyboard)

# The Qt input context Wild OS apps use (QT_IM_MODULES=wildos).
qt_add_plugin(wildinputcontextplugin
    CLASS_NAME WildInputContextPlugin
    PLUGIN_TYPE platforminputcontexts
    inputcontext/plugin.cpp
    inputcontext/wildinputcontext.cpp inputcontext/wildinputcontext.h
)
qt6_generate_wayland_protocol_client_sources(wildinputcontextplugin FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/protocols/text-input-unstable-v3.xml
)
target_link_libraries(wildinputcontextplugin PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::WaylandClient
)
install(TARGETS wildinputcontextplugin
        LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/platforminputcontexts)
install(FILES data/60-wild-keyboard.conf DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/environment.d)

# Swipe typing accuracy, off line (tests/swipe-bench.cpp); not installed:
#   ninja swipe-bench && WILD_KEYBOARD_DATA=data ./swipe-bench
qt_add_executable(swipe-bench EXCLUDE_FROM_ALL
    tests/swipe-bench.cpp
    src/predictor.cpp src/predictor.h
    src/swipe.cpp
)
target_compile_definitions(swipe-bench PRIVATE
    WILD_KEYBOARD_DATADIR="${CMAKE_INSTALL_FULL_DATADIR}/wild-keyboard")
target_link_libraries(swipe-bench PRIVATE Qt6::Core)
