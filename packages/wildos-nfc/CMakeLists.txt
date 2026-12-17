cmake_minimum_required(VERSION 3.24)
project(wildos-nfc VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus)
include(GNUInstallDirs)

add_library(nfc-ndef STATIC src/ndef.cpp src/ndef.h)
target_include_directories(nfc-ndef PUBLIC src)
target_link_libraries(nfc-ndef PUBLIC Qt6::Core)

qt_add_executable(wildos-nfc
    src/main.cpp
    src/dbustypes.h
    src/session.cpp src/session.h
    src/neard.cpp src/neard.h
    src/dispatch.cpp src/dispatch.h
)
target_link_libraries(wildos-nfc PRIVATE nfc-ndef Qt6::Core Qt6::DBus)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(ndef-test tests/ndef_test.cpp)
    target_link_libraries(ndef-test PRIVATE nfc-ndef Qt6::Test)
    add_test(NAME ndef COMMAND ndef-test)
endif()

install(TARGETS wildos-nfc RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/wildos-nfc)
install(FILES data/org.wildos.Nfc.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)
