cmake_minimum_required(VERSION 3.24)
project(wild-authenticator VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick)
# libcrypto from the phone's OpenSSL 3, which Qt's TLS backend already
# depends on; never bundled (docs/platform.md, proposed for level 2).
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
qt_standard_project_setup(REQUIRES 6.8)

# The engine: Keysmith's OATH code (src/keysmith, unchanged) and ours.
add_library(authenticator-engine STATIC
    src/keysmith/base32/base32.cpp
    src/keysmith/hmac/hmac.cpp
    src/keysmith/oath/oath.cpp
    src/keysmith/uri/uri.cpp
    src/keysmith/backups/backups.cpp
    src/crypto.cpp
    src/otp.cpp
    src/vault.cpp
    src/importers.cpp
)
target_link_libraries(authenticator-engine PUBLIC Qt6::Core OpenSSL::Crypto)
target_include_directories(authenticator-engine PUBLIC src)

qt_add_executable(wild-authenticator src/main.cpp src/app.cpp src/broker.cpp)
qt_add_qml_module(wild-authenticator
    URI WildAuthenticator
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/SetupPage.qml
        qml/LockPage.qml
        qml/CodesPage.qml
        qml/CodeRow.qml
        qml/AddPage.qml
        qml/ManualPage.qml
        qml/ImportPage.qml
        qml/AccountPage.qml
        qml/SettingsPage.qml
        qml/PasswordPage.qml
        qml/Countdown.qml
        qml/PasswordSheet.qml
    RESOURCES icon.svg
)
target_link_libraries(wild-authenticator PRIVATE authenticator-engine Qt6::Gui Qt6::Qml Qt6::Quick)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(engine-test tests/engine_test.cpp)
    target_link_libraries(engine-test PRIVATE authenticator-engine Qt6::Test)
    target_compile_definitions(engine-test PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    add_test(NAME engine COMMAND engine-test)
endif()

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-authenticator RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(FILES LICENSES/GPL-3.0-or-later.txt CREDITS DESTINATION share/licenses)
