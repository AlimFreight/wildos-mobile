cmake_minimum_required(VERSION 3.24)
project(wild-files VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Concurrent DBus)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-files
    src/main.cpp
    src/platform.cpp src/platform.h
    src/files.cpp src/files.h
    src/filelist.cpp src/filelist.h
    src/thumbnails.cpp src/thumbnails.h
)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)

qt_add_qml_module(wild-files
    URI WildFiles
    VERSION 1.0
    QML_FILES ${QML_FILES}
)

target_link_libraries(wild-files PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Concurrent Qt6::DBus
)

install(TARGETS wild-files RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.wildos.Files.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/org.wildos.Files.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
