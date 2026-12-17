cmake_minimum_required(VERSION 3.24)
project(wild-apps VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Network Qml Gui Quick)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
find_package(ZLIB REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SPEECHD REQUIRED IMPORTED_TARGET speech-dispatcher)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

# The runtime: install, verify, update, remove and run apps.
qt_add_executable(wild-apps
    src/main.cpp
    src/common.cpp src/common.h
    src/repos.cpp src/repos.h
    src/trust.cpp src/trust.h
    src/installer.cpp src/installer.h
    src/sandbox.cpp src/sandbox.h
    src/vpnservice.cpp src/vpnservice.h
    src/lifecycle.cpp src/lifecycle.h
    src/locationwatch.cpp src/locationwatch.h
    src/speech.cpp src/speech.h
    src/sources.cpp src/sources.h
)
target_link_libraries(wild-apps PRIVATE Qt6::Core Qt6::DBus Qt6::Network OpenSSL::Crypto ZLIB::ZLIB PkgConfig::SPEECHD)
install(TARGETS wild-apps RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Wild.Platform, the QML module apps use for camera, microphone and location.
qt_add_qml_module(wildplatform
    URI Wild.Platform
    VERSION 1.0
    SHARED
    PLUGIN_TARGET wildplatformplugin
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Wild/Platform
    SOURCES platform/platform.cpp platform/platform.h
)
target_include_directories(wildplatform PRIVATE platform)
target_link_libraries(wildplatform PRIVATE Qt6::Core Qt6::Qml)

set(QML_DEST ${CMAKE_INSTALL_LIBDIR}/qt6/qml/Wild/Platform)
install(TARGETS wildplatform LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(TARGETS wildplatformplugin LIBRARY DESTINATION ${QML_DEST})
install(FILES ${CMAKE_BINARY_DIR}/qml/Wild/Platform/qmldir
              ${CMAKE_BINARY_DIR}/qml/Wild/Platform/wildplatform.qmltypes
        DESTINATION ${QML_DEST})

install(DIRECTORY data/keys DESTINATION ${CMAKE_INSTALL_DATADIR}/wild-apps)
install(DIRECTORY data/repos.d DESTINATION ${CMAKE_INSTALL_DATADIR}/wild-apps)

# A daily catalogue check at a random time, so the Store opens on fresh
# data and no phone's checks fall at a time that marks it out.
install(FILES data/systemd/wild-apps-refresh.service data/systemd/wild-apps-refresh.timer
        DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)

# The file picker the broker shows when an app asks for a file or a folder.
qt_add_executable(wild-file-picker picker/main.cpp)
qt_add_qml_module(wild-file-picker
    URI WildFilePicker
    VERSION 1.0
    QML_FILES picker/Picker.qml
)
target_link_libraries(wild-file-picker PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick)
install(TARGETS wild-file-picker RUNTIME DESTINATION ${CMAKE_INSTALL_PREFIX}/libexec/wild-apps)
install(FILES data/org.wildos.FilePicker.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

# Background receivers start with the session (docs/platform.md).
install(FILES data/org.wildos.AppsBackground.desktop DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart)
