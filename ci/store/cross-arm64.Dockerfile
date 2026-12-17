# Builds Wild OS platform apps for the phone (arm64) on an x86 machine:
# the package build image plus a cross compiler and the arm64 Qt libraries
# the apps link against, with the host's Qt tools (moc, qmlcachegen).
# tools/wild-app-repo build runs in it with CMAKE_TOOLCHAIN_FILE set to
# ci/store/aarch64.cmake (ci/store/build-arm64.sh does both).
#
#   docker build -t wildos-apps-arm64 -f ci/store/cross-arm64.Dockerfile ci/store
FROM wildos-mobile-build:dev

RUN apt-get update -q && DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends \
        crossbuild-essential-arm64 curl cmake ninja-build pkgconf python3 openssl git ca-certificates file \
        qt6-base-dev-tools qt6-declarative-dev-tools qt6-tools-dev-tools \
        qt6-base-dev:arm64 qt6-declarative-dev:arm64 qt6-multimedia-dev:arm64 \
        qt6-positioning-dev:arm64 libgl-dev:arm64 libegl-dev:arm64 libxkbcommon-dev:arm64 \
        libssl-dev:arm64 zlib1g-dev:arm64 \
        clang libclang-dev protobuf-compiler perl \
    && rm -rf /var/lib/apt/lists/*

# Rust, pinned as the apps' own build containers pin it (some crates need
# newer than Debian's), with the phone's target. It comes first on PATH,
# ahead of any Debian cargo an app's build-depends brings in.
ENV RUSTUP_HOME=/opt/rustup CARGO_HOME=/opt/cargo
RUN curl -fsSLo /tmp/rustup-init https://static.rust-lang.org/rustup/archive/1.28.2/x86_64-unknown-linux-gnu/rustup-init \
 && echo "20a06e644b0d9bd2fbdbfd52d42540bdde820ea7df86e92e533c073da0cdd43c  /tmp/rustup-init" | sha256sum -c - \
 && chmod +x /tmp/rustup-init \
 && /tmp/rustup-init -y --no-modify-path --profile minimal --default-toolchain 1.91.1 \
      --target aarch64-unknown-linux-gnu \
 && rm /tmp/rustup-init  && /opt/cargo/bin/rustup toolchain install 1.100.0 --profile minimal --target aarch64-unknown-linux-gnu
# Zignal's engine pins 1.100.0 in its rust-toolchain.toml; it runs cargo
# through rustup's proxy in /opt/cargo/bin, which reads the pin.
ENV PATH=/opt/rustup/toolchains/1.91.1-x86_64-unknown-linux-gnu/bin:/opt/cargo/bin:$PATH
