cmake_minimum_required(VERSION 3.24)
project(wild-contacts VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-contacts
    src/main.cpp
    src/platform.cpp src/platform.h
    src/pim.cpp src/pim.h
)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
qt_add_qml_module(wild-contacts
    URI WildContacts
    VERSION 1.0
    QML_FILES ${QML_FILES} qml/Glyphs.js
)

target_link_libraries(wild-contacts PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)

install(TARGETS wild-contacts RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.wildos.Contacts.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/org.wildos.Contacts.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
