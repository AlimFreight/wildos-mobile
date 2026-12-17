cmake_minimum_required(VERSION 3.24)
project(wild-calculator VERSION 1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(wild-calculator src/main.cpp)
qt_add_qml_module(wild-calculator
    URI WildCalculator
    VERSION 1.0
    QML_FILES qml/Main.qml qml/Key.qml qml/engine.js
)
target_link_libraries(wild-calculator PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-calculator RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)

# Not in the bundle: ctest runs these when the store pipeline builds it.
option(BUILD_TESTING "Build the tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    add_executable(tst_engine tests/tst_engine.cpp)
    target_link_libraries(tst_engine PRIVATE Qt6::Qml)
    target_compile_definitions(tst_engine PRIVATE ENGINE_JS="${CMAKE_CURRENT_SOURCE_DIR}/qml/engine.js")
    add_test(NAME engine COMMAND tst_engine)
endif()
