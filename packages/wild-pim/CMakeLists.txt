cmake_minimum_required(VERSION 3.24)
project(wild-pim VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Network Sql)
find_package(PkgConfig REQUIRED)
# libical for iCalendar, recurrence and time zones; libsecret for account
# passwords in the login keyring. Both are already on every phone.
pkg_check_modules(ICAL REQUIRED IMPORTED_TARGET libical)
pkg_check_modules(SECRET REQUIRED IMPORTED_TARGET libsecret-1)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.5)

add_library(pim-core STATIC
    src/numbers.cpp src/numbers.h
    src/vcard.cpp src/vcard.h
    src/ical.cpp src/ical.h
    src/db.cpp src/db.h
    src/xml.cpp src/xml.h
)
target_include_directories(pim-core PUBLIC src)
target_link_libraries(pim-core PUBLIC Qt6::Core Qt6::Sql PkgConfig::ICAL)

qt_add_executable(wild-pim
    src/main.cpp
    src/service.cpp src/service.h
    src/reminders.cpp src/reminders.h
    src/dav.cpp src/dav.h
    src/secrets.cpp src/secrets.h
)
target_link_libraries(wild-pim PRIVATE pim-core Qt6::DBus Qt6::Network PkgConfig::SECRET)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(pim-test tests/pim_test.cpp)
    target_link_libraries(pim-test PRIVATE pim-core Qt6::Test)
    target_compile_definitions(pim-test PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    add_test(NAME pim COMMAND pim-test)
endif()

install(TARGETS wild-pim RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(PROGRAMS tools/wild-pim-ctl DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.wildos.Pim.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES data/org.wildos.Pim.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)
install(FILES data/wild-pim.service DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)
