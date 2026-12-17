cmake_minimum_required(VERSION 3.24)

# Name, id and version come from wildapp.json, the one place they live
# (README.md, "Renaming").
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/wildapp.json" ZIGNAL_MANIFEST)
string(JSON ZIGNAL_APP_ID GET "${ZIGNAL_MANIFEST}" id)
string(JSON ZIGNAL_APP_NAME GET "${ZIGNAL_MANIFEST}" name)
string(JSON ZIGNAL_APP_VERSION GET "${ZIGNAL_MANIFEST}" version)

project(zignal VERSION ${ZIGNAL_APP_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
qt_standard_project_setup(REQUIRES 6.8)

configure_file(src/branding.h.in "${CMAKE_CURRENT_BINARY_DIR}/branding.h" @ONLY)

# The engine: Flare's service layer, presage and libsignal, built with the
# pinned Rust toolchain into a static library. Rust never reaches the phone.
set(ZIGNAL_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine")
if(DEFINED ENV{CARGO_TARGET_DIR})
    set(ZIGNAL_CARGO_TARGET "$ENV{CARGO_TARGET_DIR}")
else()
    set(ZIGNAL_CARGO_TARGET "${CMAKE_CURRENT_BINARY_DIR}/cargo")
endif()
# Cross-compiled (ci/store/aarch64.cmake names the Rust target): cargo
# builds for the phone, into a directory of the target's name.
if(Rust_CARGO_TARGET)
    set(ZIGNAL_TARGET_ARGS --target ${Rust_CARGO_TARGET})
    set(ZIGNAL_ENGINE_LIB "${ZIGNAL_CARGO_TARGET}/${Rust_CARGO_TARGET}/release/libzignal_engine.a")
else()
    set(ZIGNAL_TARGET_ARGS)
    set(ZIGNAL_ENGINE_LIB "${ZIGNAL_CARGO_TARGET}/release/libzignal_engine.a")
endif()
# rustup's cargo, which takes the toolchain engine/rust-toolchain.toml pins,
# ahead of a bare cargo earlier on PATH.
find_program(ZIGNAL_CARGO cargo HINTS "$ENV{CARGO_HOME}/bin" "$ENV{HOME}/.cargo/bin" NO_DEFAULT_PATH)
find_program(ZIGNAL_RUSTC rustc HINTS "$ENV{CARGO_HOME}/bin" "$ENV{HOME}/.cargo/bin" NO_DEFAULT_PATH)
if(NOT ZIGNAL_CARGO)
    set(ZIGNAL_CARGO cargo)
endif()
# rustup's cargo still runs the first rustc on PATH unless told otherwise.
if(ZIGNAL_RUSTC)
    set(ZIGNAL_RUSTC_ENV RUSTC=${ZIGNAL_RUSTC})
endif()
file(GLOB_RECURSE ZIGNAL_ENGINE_SOURCES CONFIGURE_DEPENDS "${ZIGNAL_ENGINE_DIR}/src/*.rs")
add_custom_command(
    OUTPUT "${ZIGNAL_ENGINE_LIB}"
    COMMAND "${ZIGNAL_ENGINE_DIR}/fetch-upstream.sh"
    COMMAND ${CMAKE_COMMAND} -E env
            CARGO_TARGET_DIR=${ZIGNAL_CARGO_TARGET} ${ZIGNAL_RUSTC_ENV}
            "RUSTFLAGS=--remap-path-prefix=${ZIGNAL_ENGINE_DIR}=/zignal/engine --remap-path-prefix=$ENV{HOME}=/home"
            ${ZIGNAL_CARGO} build --release --locked ${ZIGNAL_TARGET_ARGS} --manifest-path "${ZIGNAL_ENGINE_DIR}/Cargo.toml"
    DEPENDS ${ZIGNAL_ENGINE_SOURCES} "${ZIGNAL_ENGINE_DIR}/Cargo.toml" "${ZIGNAL_ENGINE_DIR}/Cargo.lock"
    WORKING_DIRECTORY "${ZIGNAL_ENGINE_DIR}"
    USES_TERMINAL
    COMMENT "Building the Signal engine (Rust)")
add_custom_target(zignal-engine DEPENDS "${ZIGNAL_ENGINE_LIB}")
add_library(zignal_engine STATIC IMPORTED)
set_target_properties(zignal_engine PROPERTIES IMPORTED_LOCATION "${ZIGNAL_ENGINE_LIB}")
add_dependencies(zignal_engine zignal-engine)

qt_add_executable(zignal
    src/main.cpp
    src/app.cpp src/app.h
    src/engine.cpp src/engine.h
    src/notifier.cpp src/notifier.h)
target_include_directories(zignal PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" src)

qt_add_qml_module(zignal
    URI Zignal
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/WelcomePage.qml
        qml/RegisterPage.qml
        qml/LinkPage.qml
        qml/ThreadsPage.qml
        qml/ConversationPage.qml
        qml/Bubble.qml
        qml/Composer.qml
        qml/MessageSheet.qml
        qml/MediaPicker.qml
        qml/SafetyNumberPage.qml
        qml/SettingsPage.qml
        qml/StartPage.qml
        qml/Mark.qml
    RESOURCES
        icon.svg)

target_link_libraries(zignal PRIVATE
    Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick
    zignal_engine OpenSSL::Crypto ${CMAKE_DL_LIBS} m pthread)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS zignal RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(FILES LICENSE NOTICE.md DESTINATION share/licenses)
