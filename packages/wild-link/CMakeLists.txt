cmake_minimum_required(VERSION 3.24)
project(wild-link VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui DBus WaylandClient)
include(GNUInstallDirs)

qt_add_executable(wild-link-agent
    src/main.cpp
    src/agent.cpp src/agent.h
    src/modules.h
    src/notifications.cpp
    src/device.cpp
    src/comms.cpp
    src/photos.cpp
    src/clipboard.cpp src/clipboard.h
    src/screen.cpp src/screen.h
)
qt6_generate_wayland_protocol_client_sources(wild-link-agent FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-data-control-unstable-v1.xml
)
target_link_libraries(wild-link-agent PRIVATE Qt6::Core Qt6::Gui Qt6::DBus Qt6::WaylandClient)

install(TARGETS wild-link-agent RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/wild-link)
install(FILES data/org.wildos.Link.Send.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
