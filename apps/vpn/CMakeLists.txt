cmake_minimum_required(VERSION 3.24)
project(wild-vpn VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick)
qt_standard_project_setup(REQUIRES 6.8)

# The engine: the LEAP provider bootstrap ported from Bitmask, and reading
# standard WireGuard and OpenVPN files.
add_library(vpn-engine STATIC src/leap.cpp src/configs.cpp)
target_link_libraries(vpn-engine PUBLIC Qt6::Core Qt6::Network)
target_include_directories(vpn-engine PUBLIC src)

qt_add_executable(wild-vpn src/main.cpp src/vpn.cpp src/broker.cpp)
qt_add_qml_module(wild-vpn
    URI WildVpn
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/HomePage.qml
        qml/ConnectButton.qml
        qml/LocationsPage.qml
        qml/AddPage.qml
        qml/ImportPage.qml
        qml/ProfilePage.qml
        qml/RiseupPage.qml
    RESOURCES icon.svg data/riseup-ca.crt
)
target_link_libraries(wild-vpn PRIVATE vpn-engine Qt6::Gui Qt6::Qml Qt6::Quick)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(engine-test tests/engine_test.cpp)
    target_link_libraries(engine-test PRIVATE vpn-engine Qt6::Test)
    target_compile_definitions(engine-test PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    add_test(NAME engine COMMAND engine-test)
endif()

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-vpn RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(FILES LICENSES/GPL-3.0-or-later.txt CREDITS DESTINATION share/licenses)
