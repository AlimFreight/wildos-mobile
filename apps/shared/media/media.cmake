# Shared by Reel and Encore: the YouTube engine (Rust, built here with
# cargo into a static library), the C++ services around it, and the QML
# pieces both apps draw with. Each app's CMakeLists includes this file and
# calls wild_media_app(TARGET URI QML_FILES...).
#
# The Rust build is reproducible the same way the C++ one is: Cargo.lock pins
# every crate and the source path is mapped away. The build directory stays
# out of RUSTFLAGS on purpose: cargo hashes RUSTFLAGS into every symbol
# name, so a path there makes two builds in two directories differ.

set(WILD_MEDIA_DIR ${CMAKE_CURRENT_LIST_DIR})
set(WILD_YTENGINE_DIR ${CMAKE_CURRENT_LIST_DIR}/../ytengine)

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick Multimedia Network DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBAV REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)
find_program(CARGO cargo REQUIRED)

set(YTE_TARGET_DIR ${CMAKE_BINARY_DIR}/cargo)
# Cross-compiled (ci/store/build-arm64.sh), cargo builds for the phone's
# processor and puts the library under that target's directory.
set(YTE_CARGO_TARGET_ARGS)
set(YTE_RELEASE_DIR ${YTE_TARGET_DIR}/release)
if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    set(YTE_CARGO_TARGET_ARGS --target aarch64-unknown-linux-gnu)
    set(YTE_RELEASE_DIR ${YTE_TARGET_DIR}/aarch64-unknown-linux-gnu/release)
endif()
set(YTE_LIB ${YTE_RELEASE_DIR}/libytengine.a)
file(GLOB YTE_SOURCES ${WILD_YTENGINE_DIR}/src/*.rs)
add_custom_command(
    OUTPUT ${YTE_LIB}
    COMMAND ${CMAKE_COMMAND} -E env
        CARGO_TARGET_DIR=${YTE_TARGET_DIR}
        "RUSTFLAGS=--remap-path-prefix=${WILD_YTENGINE_DIR}=ytengine"
        ${CARGO} build --release --locked ${YTE_CARGO_TARGET_ARGS} --manifest-path ${WILD_YTENGINE_DIR}/Cargo.toml
    DEPENDS ${YTE_SOURCES} ${WILD_YTENGINE_DIR}/Cargo.toml ${WILD_YTENGINE_DIR}/Cargo.lock
    COMMENT "Building the YouTube engine (RustyPipe)"
    VERBATIM)
add_custom_target(ytengine_build DEPENDS ${YTE_LIB})
add_library(ytengine STATIC IMPORTED)
set_target_properties(ytengine PROPERTIES IMPORTED_LOCATION ${YTE_LIB})
add_dependencies(ytengine ytengine_build)

set(WILD_MEDIA_SOURCES
    ${WILD_MEDIA_DIR}/ytengine.cpp ${WILD_MEDIA_DIR}/ytengine.h
    ${WILD_MEDIA_DIR}/streamserver.cpp ${WILD_MEDIA_DIR}/streamserver.h
    ${WILD_MEDIA_DIR}/store.cpp ${WILD_MEDIA_DIR}/store.h
    ${WILD_MEDIA_DIR}/downloader.cpp ${WILD_MEDIA_DIR}/downloader.h
    ${WILD_MEDIA_DIR}/mpris.cpp ${WILD_MEDIA_DIR}/mpris.h
    ${WILD_MEDIA_DIR}/mediaapp.cpp ${WILD_MEDIA_DIR}/mediaapp.h)

file(GLOB WILD_MEDIA_QML RELATIVE ${WILD_MEDIA_DIR}/qml ${WILD_MEDIA_DIR}/qml/*.qml ${WILD_MEDIA_DIR}/qml/*.js)

function(wild_media_app target uri)
    cmake_parse_arguments(ARG "" "" "QML_FILES;SOURCES" ${ARGN})
    qt_add_executable(${target} ${ARG_SOURCES} ${WILD_MEDIA_SOURCES})
    set(shared)
    foreach(f ${ARG_QML_FILES})
        get_filename_component(n ${f} NAME)
        set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${n})
    endforeach()
    foreach(f ${WILD_MEDIA_QML})
        set_source_files_properties(${WILD_MEDIA_DIR}/qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
        list(APPEND shared ${WILD_MEDIA_DIR}/qml/${f})
    endforeach()
    qt_add_qml_module(${target}
        URI ${uri}
        VERSION 1.0
        QML_FILES ${ARG_QML_FILES} ${shared})
    target_include_directories(${target} PRIVATE ${WILD_MEDIA_DIR})
    target_link_libraries(${target} PRIVATE
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Multimedia Qt6::Network Qt6::DBus
        PkgConfig::LIBAV ytengine ssl crypto Threads::Threads ${CMAKE_DL_LIBS} m)
    install(TARGETS ${target} RUNTIME DESTINATION bin)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/icon.svg DESTINATION share)
    install(FILES ${WILD_YTENGINE_DIR}/../CREDITS.md ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE DESTINATION share/doc)
endfunction()

find_package(Threads REQUIRED)
