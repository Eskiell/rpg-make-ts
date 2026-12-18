FROM debian:trixie-slim AS builder
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build qt6-base-dev libpq-dev ca-certificates python3 \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY cmake/ cmake/
COPY scripts/ scripts/
COPY src/ src/
COPY server/panel.py server/
COPY server/web/ server/web/
COPY tests/ tests/
RUN cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release -DRPG_SERVER_ONLY=ON \
      -DRPG_WITH_POSTGRES=ON -DCMAKE_INSTALL_PREFIX=/opt/rpg \
    && cmake --build build --parallel 3 && ctest --test-dir build --output-on-failure --timeout 90 \
    && cmake --install build

FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    libqt6gui6 libqt6network6 libpq5 ca-certificates python3 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --uid 10001 --home-dir /data --create-home rpg
COPY --from=builder /opt/rpg/ /opt/rpg/
WORKDIR /data
USER rpg
ENTRYPOINT ["/opt/rpg/bin/rpg-server"]
CMD ["--world-dir", "/data", "--panel-bind", "0.0.0.0", "--bind", "0.0.0.0"]
