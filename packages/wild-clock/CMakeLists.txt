cmake_minimum_required(VERSION 3.24)
project(wild-clock VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-clock
    src/main.cpp
    src/platform.cpp src/platform.h
    src/clock.cpp src/clock.h
    src/schedule.cpp src/schedule.h
)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)

qt_add_qml_module(wild-clock
    URI WildClock
    VERSION 1.0
    QML_FILES ${QML_FILES}
)

target_link_libraries(wild-clock PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)

# The wake-up side needs nothing but Qt Core.
add_executable(wild-alarmd src/alarmd.cpp src/schedule.cpp src/schedule.h)
target_link_libraries(wild-alarmd PRIVATE Qt6::Core)

install(TARGETS wild-clock RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS wild-alarmd RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/wild-clock)
install(FILES org.wildos.Clock.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/org.wildos.Clock.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
