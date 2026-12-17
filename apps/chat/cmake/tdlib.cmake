# TDLib, Telegram's client library, built from upstream source as part of
# the bundle. It is not in Debian, and an app may carry private libraries
# (docs/platform.md), so it is linked in statically: one binary, nothing for
# the sandbox's loader to find. OpenSSL and zlib come from the phone, as the
# platform's security fixes must reach every app at once.
#
# Upstream stopped tagging releases after v1.8.0; each release is the commit
# that sets the version in CMakeLists.txt. The pin is that commit and the
# SHA-256 of GitHub's archive of it. To move to a newer TDLib, take the next
# "Update version to 1.8.N." commit and its archive's hash (docs/decisions.md D83).
#
# -DTDLIB_PREFIX=DIR (or the environment variable) uses an already installed
# TDLib instead, for development only: published bundles always build the
# pinned source. -DTDLIB_TARBALL=FILE builds from a local copy of the
# archive, for offline builds; the hash is checked either way.

set(TDLIB_VERSION 1.8.70)
set(TDLIB_COMMIT 23383aef218a3123f02b744bfa91bde21056a814)
set(TDLIB_SHA256 322517e8b7ab6b7035a998f52890d6f13c7a06909b879e30484cf806140929cc)
set(TDLIB_PREFIX "$ENV{TDLIB_PREFIX}" CACHE PATH "An installed TDLib to use instead of building the pinned source")
set(TDLIB_TARBALL "$ENV{TDLIB_TARBALL}" CACHE FILEPATH "A local copy of the pinned TDLib source archive")

if(TDLIB_PREFIX)
    # The pinned source still goes beside the bundle (the source archive
    # takes what lands under a -prefix/src directory), even though this
    # build links a TDLib built from it earlier.
    set(_td_archive "${CMAKE_BINARY_DIR}/tdlib-source-prefix/src/td-${TDLIB_COMMIT}.tar.gz")
    if(NOT EXISTS "${_td_archive}")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/tdlib-source-prefix/src")
        if(TDLIB_TARBALL)
            file(COPY_FILE "${TDLIB_TARBALL}" "${_td_archive}")
        else()
            file(DOWNLOAD "https://github.com/tdlib/td/archive/${TDLIB_COMMIT}.tar.gz" "${_td_archive}"
                 EXPECTED_HASH SHA256=${TDLIB_SHA256})
        endif()
    endif()
    file(SHA256 "${_td_archive}" _td_got)
    if(NOT _td_got STREQUAL TDLIB_SHA256)
        message(FATAL_ERROR "TDLib archive does not match the pin")
    endif()
    find_package(Td ${TDLIB_VERSION} REQUIRED PATHS "${TDLIB_PREFIX}" NO_DEFAULT_PATH)
    add_library(tdlib INTERFACE)
    target_link_libraries(tdlib INTERFACE Td::TdJsonStatic)
    # Harmless for a TDLib built without it, needed for one built with it.
    target_link_options(tdlib INTERFACE -flto=4)
    return()
endif()

include(ExternalProject)
if(TDLIB_TARBALL)
    set(_td_url "${TDLIB_TARBALL}")
else()
    set(_td_url "https://github.com/tdlib/td/archive/${TDLIB_COMMIT}.tar.gz")
endif()

set(_td_install "${CMAKE_BINARY_DIR}/tdlib-install")
# Size over speed: TDLib's own work is network bound, and every megabyte is
# downloaded and stored on the phone. Sections and link-time optimisation
# let the linker drop what the app never calls.
set(_td_flags "${CMAKE_CXX_FLAGS} -ffunction-sections -fdata-sections")
set(_td_cflags "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections")

# Cross-compiled (ci/store/build-arm64.sh), TDLib's own code generators
# have to run here first: a native configure of the same source builds its
# prepare_cross_compiling target, which writes the generated files into
# the source tree, and the cross build then uses them (TDLib's README).
set(_td_source_args
    URL "${_td_url}"
    URL_HASH SHA256=${TDLIB_SHA256}
    DOWNLOAD_NAME "td-${TDLIB_COMMIT}.tar.gz"
    DOWNLOAD_EXTRACT_TIMESTAMP OFF
    PATCH_COMMAND ${CMAKE_COMMAND} -DTD_COMMIT=${TDLIB_COMMIT} -P ${CMAKE_CURRENT_LIST_DIR}/td-pin-revision.cmake)
set(_td_cross_args)
if(CMAKE_CROSSCOMPILING)
    ExternalProject_Add(tdlib-generate
        ${_td_source_args}
        CMAKE_COMMAND ${CMAKE_COMMAND} -E env --unset=CMAKE_TOOLCHAIN_FILE CC=gcc CXX=g++ ${CMAKE_COMMAND}
        CMAKE_ARGS -DTD_GENERATE_SOURCE_FILES=ON
        BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target prepare_cross_compiling
        INSTALL_COMMAND ""
        LOG_CONFIGURE ON
        LOG_BUILD ON
        LOG_OUTPUT_ON_FAILURE ON)
    ExternalProject_Get_Property(tdlib-generate SOURCE_DIR)
    # The source tdlib-generate unpacked and generated into; nothing to fetch.
    set(_td_source_args SOURCE_DIR ${SOURCE_DIR} DOWNLOAD_COMMAND ${CMAKE_COMMAND} -E true
        PATCH_COMMAND "" DEPENDS tdlib-generate)
    set(_td_cross_args -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
endif()

ExternalProject_Add(tdlib-build
    ${_td_source_args}
    CMAKE_ARGS
        ${_td_cross_args}
        -DCMAKE_BUILD_TYPE=MinSizeRel
        -DCMAKE_INSTALL_PREFIX=${_td_install}
        -DCMAKE_INSTALL_LIBDIR=lib
        -DCMAKE_CXX_FLAGS=${_td_flags}
        -DCMAKE_C_FLAGS=${_td_cflags}
        -DTD_INSTALL_SHARED_LIBRARIES=OFF
        -DTD_INSTALL_STATIC_LIBRARIES=ON
        -DTD_ENABLE_JNI=OFF
        -DBUILD_TESTING=OFF
        -DTD_ENABLE_LTO=ON
    BUILD_BYPRODUCTS
        ${_td_install}/lib/libtdjson_static.a
    LOG_CONFIGURE ON
    LOG_BUILD ON
    LOG_INSTALL ON
    LOG_OUTPUT_ON_FAILURE ON
)

find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

# The static archives in link order (each depends only on those after it).
set(_td_libs tdjson_static tdjson_private tdclient tdcore tdapi tdmtproto tde2e tdnet tddb tdsqlite tdactor tdutils)
set(_td_paths "")
foreach(_l IN LISTS _td_libs)
    list(APPEND _td_paths "${_td_install}/lib/lib${_l}.a")
endforeach()
file(MAKE_DIRECTORY "${_td_install}/include")
add_library(tdlib INTERFACE)
add_dependencies(tdlib tdlib-build)
target_include_directories(tdlib INTERFACE "${_td_install}/include")
# TDLib is compiled for link-time optimisation, so the app links with it:
# about 3 MB less than without (28.7 MB to 25.5 MB), most of it code no
# path from the app reaches.
target_link_options(tdlib INTERFACE -flto=4)
target_link_libraries(tdlib INTERFACE
    -Wl,--start-group ${_td_paths} -Wl,--end-group
    OpenSSL::SSL OpenSSL::Crypto ZLIB::ZLIB Threads::Threads ${CMAKE_DL_LIBS})
