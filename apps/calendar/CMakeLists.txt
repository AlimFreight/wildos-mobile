cmake_minimum_required(VERSION 3.24)
project(wild-calendar VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(wild-calendar src/main.cpp src/store.cpp src/store.h)
file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
qt_add_qml_module(wild-calendar
    URI WildCalendar
    VERSION 1.0
    QML_FILES ${QML_FILES} qml/dates.js
    RESOURCES icon.svg
)
target_link_libraries(wild-calendar PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-calendar RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(FILES LICENSES/GPL-3.0-or-later.txt CREDITS DESTINATION share/licenses)

option(BUILD_TESTING "Build the tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    add_executable(tst_dates tests/tst_dates.cpp)
    target_link_libraries(tst_dates PRIVATE Qt6::Qml)
    target_compile_definitions(tst_dates PRIVATE DATES_JS="${CMAKE_CURRENT_SOURCE_DIR}/qml/dates.js")
    add_test(NAME dates COMMAND tst_dates)
endif()
