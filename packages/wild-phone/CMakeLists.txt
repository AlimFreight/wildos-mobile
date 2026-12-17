cmake_minimum_required(VERSION 3.24)
project(wild-phone VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick DBus Positioning)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-phone
    src/main.cpp
    src/platform.cpp src/platform.h
    src/modem.cpp src/modem.h
    src/calls.cpp src/calls.h
    src/voicelevel.cpp src/voicelevel.h
    src/aml.cpp src/aml.h
)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
file(GLOB ASSET_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} assets/*)

qt_add_qml_module(wild-phone
    URI WildPhone
    VERSION 1.0
    QML_FILES ${QML_FILES}
    RESOURCES ${ASSET_FILES}
)

target_link_libraries(wild-phone PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Positioning
    PkgConfig::PIPEWIRE
)

install(TARGETS wild-phone RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY data/tones DESTINATION ${CMAKE_INSTALL_DATADIR}/wild-phone)
install(FILES org.wildos.Phone.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/org.wildos.Phone.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES org.wildos.Phone-daemon.desktop DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/xdg/autostart)
