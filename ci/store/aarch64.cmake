# Cross-compiling Wild OS apps for the phone (arm64) in the image from
# ci/store/cross-arm64.Dockerfile: Debian's multiarch libraries, the host's
# Qt tools through QT_HOST_PATH.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(CMAKE_LIBRARY_ARCHITECTURE aarch64-linux-gnu)
set(PKG_CONFIG_EXECUTABLE /usr/bin/aarch64-linux-gnu-pkg-config CACHE FILEPATH "")
set(QT_HOST_PATH /usr CACHE PATH "")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_ROOT_PATH / /usr/aarch64-linux-gnu)

# Corrosion (Rust crates in CMake, the browser's ad blocker) builds for the phone.
set(Rust_CARGO_TARGET aarch64-unknown-linux-gnu CACHE STRING "")
# Corrosion is a tool of this machine, under its own architecture's path.
if(EXISTS /usr/lib/x86_64-linux-gnu/cmake/Corrosion)
    set(Corrosion_DIR /usr/lib/x86_64-linux-gnu/cmake/Corrosion CACHE PATH "")
endif()
