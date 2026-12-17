cmake_minimum_required(VERSION 3.24)
project(platform-probe VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick DBus)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(platform-probe src/main.cpp)
qt_add_qml_module(platform-probe
    URI PlatformProbe
    VERSION 1.0
    QML_FILES qml/Main.qml
)
target_link_libraries(platform-probe PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)

install(TARGETS platform-probe RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
