cmake_minimum_required(VERSION 3.24)
project(wild-photos VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Multimedia Concurrent DBus Sql)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-photos
    src/main.cpp
    src/platform.cpp src/platform.h
    src/exif.cpp src/exif.h
    src/library.cpp src/library.h
    src/thumbnails.cpp src/thumbnails.h
    src/sharer.cpp src/sharer.h
)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
file(GLOB ASSET_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} assets/*)

qt_add_qml_module(wild-photos
    URI WildPhotos
    VERSION 1.0
    QML_FILES ${QML_FILES}
    RESOURCES ${ASSET_FILES}
)

target_link_libraries(wild-photos PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Multimedia Qt6::Concurrent Qt6::DBus Qt6::Sql
)

install(TARGETS wild-photos RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.wildos.Photos.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/org.wildos.Photos.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
