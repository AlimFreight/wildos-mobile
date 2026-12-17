cmake_minimum_required(VERSION 3.24)
project(wild-camera VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Multimedia Concurrent DBus)
find_package(ZXing REQUIRED)
# libcamera for phones whose cameras Qt Multimedia cannot open (the Pixel
# 6). Without it the app builds with a stand-in that finds no cameras.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBCAMERA IMPORTED_TARGET libcamera>=0.7)
# Video from the libcamera frames is encoded with FFmpeg's libraries directly
# (src/videowriter.h says why not through Qt).
pkg_check_modules(LIBAV IMPORTED_TARGET libavcodec libavformat libavutil)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(wild-camera
    src/main.cpp
    src/platform.cpp src/platform.h
    src/camerabackend.cpp src/camerabackend.h
    src/scanner.cpp src/scanner.h
    src/libcamerasource.h
)
if(LIBCAMERA_FOUND AND LIBAV_FOUND)
    target_sources(wild-camera PRIVATE src/libcamerasource.cpp src/videowriter.cpp src/videowriter.h
        src/photoprocess.cpp src/photoprocess.h)
    target_link_libraries(wild-camera PRIVATE PkgConfig::LIBCAMERA PkgConfig::LIBAV)
else()
    target_sources(wild-camera PRIVATE src/libcamerastub.cpp)
endif()

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
file(GLOB ASSET_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} assets/*)

qt_add_qml_module(wild-camera
    URI WildCamera
    VERSION 1.0
    QML_FILES ${QML_FILES}
    RESOURCES ${ASSET_FILES}
)

# The package version, for Settings > About.
file(STRINGS debian/changelog _changelog_top LIMIT_COUNT 1)
string(REGEX MATCH "[(]([^)]+)[)]" _version_match "${_changelog_top}")
target_compile_definitions(wild-camera PRIVATE WILD_CAMERA_VERSION="${CMAKE_MATCH_1}")

target_link_libraries(wild-camera PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Multimedia Qt6::Concurrent Qt6::DBus
    ZXing::ZXing
)

install(TARGETS wild-camera RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.wildos.Camera.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/org.wildos.Camera.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
