ARG DEBIAN=amd64/debian:trixie-slim
ARG TARGET=amd64
ARG COMPILER_BASE=sdk
FROM --platform=linux/${TARGET} ${DEBIAN} AS sdk
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build qt6-base-dev ca-certificates patchelf \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src

# Run the compiler, moc and rcc natively, even when the SDK and the final
# smoke test run under emulation. Both stages use Debian's matching Qt releases.
FROM ${COMPILER_BASE} AS compiler
WORKDIR /src
ARG TRIPLET=x86_64-linux-gnu
RUN if [ ! -x /usr/bin/cmake ]; then \
        apt-get update && apt-get install -y --no-install-recommends \
            build-essential cmake ninja-build qt6-base-dev ca-certificates \
            "g++-$(echo "$TRIPLET" | tr _ -)" && rm -rf /var/lib/apt/lists/*; \
    fi
COPY --from=sdk /usr/lib/${TRIPLET}/ /usr/lib/${TRIPLET}/
COPY --from=sdk /usr/include/${TRIPLET}/ /usr/include/${TRIPLET}/
COPY CMakeLists.txt ./
COPY cmake/ cmake/
COPY scripts/ scripts/
COPY src/ src/
ARG JOBS=3
RUN set -eu; \
    host=$(dpkg-architecture -qDEB_HOST_MULTIARCH); \
    if [ "$host" != "$TRIPLET" ]; then \
        set -- -DCMAKE_SYSTEM_NAME=Linux "-DCMAKE_SYSTEM_PROCESSOR=${TRIPLET%%-*}" \
            "-DCMAKE_C_COMPILER=$TRIPLET-gcc" "-DCMAKE_CXX_COMPILER=$TRIPLET-g++" \
            -DQT_HOST_PATH=/usr "-DQT_HOST_PATH_CMAKE_DIR=/usr/lib/$host/cmake"; \
    fi; \
    cmake -G Ninja -S . -B build "$@" -DCMAKE_BUILD_TYPE=Release \
        -DRPG_PLAYER_ONLY=ON -DBUILD_TESTING=OFF \
    && cmake --build build --target RPGPlayer --parallel "${JOBS}"

# Qt loads the platform, codecs and TLS libraries dynamically. Collect their
# dependencies too, but always use the target OS's glibc and dynamic loader.
FROM sdk AS builder
COPY --from=compiler /src/build/RPGPlayer /src/build/ThirdPartyNotices.txt /src/build/CMakeCache.txt build/
RUN set -eu; \
    libs="/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)"; \
    qt="$libs/qt6/plugins"; \
    mkdir -p /runtime/lib /runtime/licenses /runtime/plugins/platforms \
        /runtime/plugins/imageformats /runtime/plugins/tls; \
    cp build/RPGPlayer build/ThirdPartyNotices.txt /runtime/; \
    strip /runtime/RPGPlayer; \
    patchelf --force-rpath --set-rpath '$ORIGIN/lib' /runtime/RPGPlayer; \
    printf '[Paths]\nPrefix = .\nPlugins = plugins\n' > /runtime/qt.conf; \
    plugins="$qt/platforms/libqxcb.so $qt/platforms/libqoffscreen.so \
        $qt/tls/libqopensslbackend.so $qt/imageformats/*.so"; \
    for file in $plugins; do \
        cp -L "$file" "/runtime/plugins/${file#"$qt/"}"; \
    done; \
    ldd build/RPGPlayer $plugins > /tmp/dependencies; \
    awk '$2 == "=>" && $3 ~ /^\// && $1 !~ /^lib(c|dl|m|pthread|rt|resolv|util)\.so\./ {print $3}' \
        /tmp/dependencies | sort -u > /tmp/libraries; \
    cp -L $(cat /tmp/libraries) /runtime/lib/; \
    patchelf --remove-rpath /runtime/lib/*; \
    test -f /runtime/lib/libssl.so.3; \
    test -f /runtime/lib/libcrypto.so.3; \
    dpkg-query -S $(readlink -f $plugins $(cat /tmp/libraries)) > /tmp/owners; \
    for pkg in $(cut -d: -f1 /tmp/owners | sort -u); do \
        cp -L "/usr/share/doc/$pkg/copyright" "/runtime/licenses/$pkg.txt"; \
    done; \
    cp -L /usr/share/common-licenses/* /runtime/licenses/; \
    case "$(dpkg --print-architecture)" in \
        amd64) arch=x86_64 ;; arm64) arch=arm64 ;; *) exit 1 ;; \
    esac; \
    version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/CMakeCache.txt); \
    test -n "$version"; \
    printf '{"platform":"linux-%s","version":"%s"}\n' "$arch" "$version" > /runtime/runtime.json

# Verify loading on a clean base without a system Qt installation.
FROM --platform=linux/${TARGET} ${DEBIAN}
ENV LANG=C.UTF-8
WORKDIR /runtime
COPY --from=builder /runtime/ ./
RUN QT_QPA_PLATFORM=offscreen ./RPGPlayer --help \
    && LD_LIBRARY_PATH="$PWD/lib" ldd plugins/*/*.so > /tmp/plugins \
    && ! grep 'not found' /tmp/plugins
