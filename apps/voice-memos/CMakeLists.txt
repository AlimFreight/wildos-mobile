cmake_minimum_required(VERSION 3.24)
project(wild-voice-memos VERSION 1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(wild-voice-memos src/main.cpp)
qt_add_qml_module(wild-voice-memos
    URI WildVoiceMemos
    VERSION 1.0
    QML_FILES qml/Main.qml qml/RecordingRow.qml
)
target_link_libraries(wild-voice-memos PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-voice-memos RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
