cmake_minimum_required(VERSION 3.24)

# The name, version and id live in wildapp.json alone; the binary and its
# window take them from there, so a rename is one file and the icon.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/wildapp.json" WILDAPP)
string(JSON APP_NAME GET "${WILDAPP}" name)
string(JSON APP_ID GET "${WILDAPP}" id)
string(JSON APP_VERSION GET "${WILDAPP}" version)

project(wild-chat VERSION ${APP_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui DBus Multimedia Qml Quick)
find_package(PkgConfig REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)

include(cmake/tdlib.cmake)

# Telegram API credentials for this build (README.md). Without them the app
# builds and runs, and says it is not set up.
set(WILD_CHAT_API_ID "$ENV{WILD_CHAT_API_ID}" CACHE STRING "Telegram api_id from my.telegram.org")
set(WILD_CHAT_API_HASH "$ENV{WILD_CHAT_API_HASH}" CACHE STRING "Telegram api_hash from my.telegram.org")
option(WILD_CHAT_TEST_DC "Use Telegram's test servers" OFF)
if(NOT WILD_CHAT_API_ID)
    set(WILD_CHAT_API_ID 0)
endif()

# Opus for voice messages, linked in: it is not part of the platform.
find_library(OPUS_STATIC NAMES libopus.a REQUIRED)
find_path(OPUS_INCLUDE opus/opus.h REQUIRED)

qt_add_executable(wild-chat
    src/main.cpp
    src/td.cpp src/td.h
    src/telegram.cpp src/telegram.h
    src/chatlist.cpp src/chatlist.h
    src/messages.cpp src/messages.h
    src/notifier.cpp src/notifier.h
    src/broker.cpp src/broker.h
    src/voice.cpp src/voice.h
    src/camera.cpp src/camera.h
    src/gallery.cpp src/gallery.h
    src/theme.cpp src/theme.h
    src/demo.cpp src/demo.h
)
qt_add_qml_module(wild-chat
    URI WildChat
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/ChatsPage.qml
        qml/ChatRow.qml
        qml/ChatAvatar.qml
        qml/TypingBubble.qml
        qml/SponsoredCard.qml
        qml/ConversationPage.qml
        qml/MessageRow.qml
        qml/Bubble.qml
        qml/Composer.qml
        qml/AttachSheet.qml
        qml/MessageSheet.qml
        qml/ChatSheet.qml
        qml/CameraPage.qml
        qml/MediaViewer.qml
        qml/VoicePlayer.qml
        qml/SignInPage.qml
        qml/NotConfiguredPage.qml
        qml/SettingsPage.qml
        qml/CodeBoxes.qml
        qml/Toast.qml
    RESOURCES
        icon.svg
)
target_compile_definitions(wild-chat PRIVATE
    WILD_APP_NAME="${APP_NAME}"
    WILD_APP_ID="${APP_ID}"
    WILD_APP_VERSION="${APP_VERSION}"
    WILD_CHAT_API_ID=${WILD_CHAT_API_ID}
    WILD_CHAT_API_HASH="${WILD_CHAT_API_HASH}"
    WILD_CHAT_TEST_DC=$<BOOL:${WILD_CHAT_TEST_DC}>
)
target_include_directories(wild-chat PRIVATE ${OPUS_INCLUDE})
target_link_libraries(wild-chat PRIVATE
    Qt6::Core Qt6::Gui Qt6::DBus Qt6::Multimedia Qt6::Qml Qt6::Quick
    tdlib ${OPUS_STATIC})
# Everything TDLib and Opus carry that the app never calls is dropped.
target_link_options(wild-chat PRIVATE -Wl,--gc-sections -Wl,--as-needed)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-chat RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
