# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Development image for HARMless: Clang, CMake, Ninja and the libraries SDL3
# needs on Linux. SDL3 itself is pinned and built by the project, not here.
# The Windows and Android SDKs are not in the image; see fetch-windows-sdk.sh
# and fetch-android-sdk.sh.
#
# Stages: "base" builds for Linux; "dev", the default, adds the Android NDK.

FROM mcr.microsoft.com/devcontainers/base:ubuntu-24.04 AS base

ARG LLVM_VERSION=20
ARG XWIN_VERSION=0.10.0
ARG XWIN_SHA256_X86_64=d870eb4b2f390878af6da1ccd3cf321d22fcb72720984853b4be732ae597fc88
ARG XWIN_SHA256_AARCH64=6d56d28537a86f37aa3d041318898f25ee3100c6b6ec332ad873c28faf37be23

RUN set -eux; \
    export DEBIAN_FRONTEND=noninteractive; \
    apt-get update; \
    apt-get install -y --no-install-recommends \
        clang-${LLVM_VERSION} lld-${LLVM_VERSION} llvm-${LLVM_VERSION} \
        clangd-${LLVM_VERSION} clang-format-${LLVM_VERSION} \
        clang-tidy-${LLVM_VERSION} \
        cmake ninja-build pkg-config git-lfs gdb ccache \
        # Game data preparation (tools/prepare-data.sh)
        7zip unshield \
        # SDL3 build dependencies (SDL docs/README-linux.md)
        libasound2-dev libpulse-dev libpipewire-0.3-dev libjack-dev \
        libsndio-dev libaudio-dev \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev \
        libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
        libwayland-dev libdecor-0-dev wayland-protocols \
        libdrm-dev libgbm-dev libgl1-mesa-dev libgles2-mesa-dev \
        libegl1-mesa-dev libvulkan-dev \
        libdbus-1-dev libibus-1.0-dev libudev-dev liburing-dev \
        libfribidi-dev libthai-dev; \
    rm -rf /var/lib/apt/lists/*

# Unversioned clang, clang-cl, lld-link, llvm-lib, llvm-rc and friends.
ENV PATH=/usr/lib/llvm-${LLVM_VERSION}/bin:${PATH} \
    CC=clang \
    CXX=clang++

RUN set -eux; \
    case "$(uname -m)" in \
        x86_64)  arch=x86_64;  sha="${XWIN_SHA256_X86_64}" ;; \
        aarch64) arch=aarch64; sha="${XWIN_SHA256_AARCH64}" ;; \
        *) echo "unsupported architecture $(uname -m)"; exit 1 ;; \
    esac; \
    name="xwin-${XWIN_VERSION}-${arch}-unknown-linux-musl"; \
    curl -fsSL -o /tmp/xwin.tar.gz \
        "https://github.com/Jake-Shadle/xwin/releases/download/${XWIN_VERSION}/${name}.tar.gz"; \
    echo "${sha}  /tmp/xwin.tar.gz" | sha256sum -c -; \
    tar -xzf /tmp/xwin.tar.gz -C /usr/local/bin --strip-components=1 "${name}/xwin"; \
    rm /tmp/xwin.tar.gz; \
    # Empty mount point for the Windows SDK volume. A new named volume copies
    # this ownership, so the vscode user can write to it.
    mkdir -p /opt/xwin; \
    chown vscode:vscode /opt/xwin; \
    clang --version; clang-cl --version; lld-link --version; xwin --version

FROM base AS dev

ARG NDK_VERSION=r30
ARG NDK_SHA256=753611f410d002cfcd3f3dc2ef49aad532089d3180b436c060a90bf0fcb64df2

# QEMU runs the ARM64 Android tests, which are linked statically. The JDK and
# zip are for tools/build-apk.sh.
# Google publishes the Linux NDK for x86-64 hosts only, so on an ARM64 host
# this stage has no NDK and the Android preset does not work.
RUN set -eux; \
    export DEBIAN_FRONTEND=noninteractive; \
    apt-get update; \
    apt-get install -y --no-install-recommends \
        openjdk-21-jdk-headless qemu-user-static unzip zip; \
    rm -rf /var/lib/apt/lists/*; \
    if [ "$(uname -m)" = x86_64 ]; then \
        curl -fsSL -o /tmp/ndk.zip \
            "https://dl.google.com/android/repository/android-ndk-${NDK_VERSION}-linux.zip"; \
        echo "${NDK_SHA256}  /tmp/ndk.zip" | sha256sum -c -; \
        unzip -q /tmp/ndk.zip -d /opt; \
        mv "/opt/android-ndk-${NDK_VERSION}" /opt/android-ndk; \
        rm /tmp/ndk.zip; \
    fi

# Mount point for the Android SDK volume, as for /opt/xwin above.
RUN install -d -o vscode -g vscode /opt/android-sdk

ENV ANDROID_NDK_HOME=/opt/android-ndk \
    ANDROID_SDK_ROOT=/opt/android-sdk
