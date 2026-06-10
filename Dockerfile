# ── Stage 1: Build ──────────────────────────────────────────────────────────
FROM ubuntu:22.04 AS builder

LABEL stage="builder"

# Install build dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    git \
    ca-certificates \
    libssl-dev \
    libz-dev \
    libbz2-dev \
    libexpat1-dev \
    libjsoncpp-dev \
    uuid-dev \
    && rm -rf /var/lib/apt/lists/*

# Build and install Drogon (HTTP framework)
WORKDIR /tmp/drogon
RUN git clone --depth 1 --branch v1.9.8 https://github.com/drogonframework/drogon.git . \
    && git submodule update --init \
    && mkdir build && cd build \
    && cmake .. -DCMAKE_BUILD_TYPE=Release \
    && make -j$(nproc) \
    && make install \
    && ldconfig

# Build the CH Routing Engine
WORKDIR /src
COPY . .

RUN cmake -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCH_BUILD_TESTS=OFF \
    -DCH_BUILD_SERVER=ON \
    -DCH_BUILD_TOOLS=ON \
    && cmake --build build -j$(nproc)

# ── Stage 2: Runtime ────────────────────────────────────────────────────────
FROM ubuntu:22.04 AS runtime

RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3 \
    libjsoncpp25 \
    libuuid1 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Copy built artifacts from builder stage
COPY --from=builder /usr/local/lib/libdrogon* /usr/local/lib/
COPY --from=builder /usr/local/lib/libtrantor* /usr/local/lib/
RUN ldconfig

COPY --from=builder /src/build/ch-server/ch-server /usr/local/bin/ch-server
COPY --from=builder /src/build/ch-tools/ch-osm-import /usr/local/bin/ch-osm-import
COPY --from=builder /src/ch-server/config.json /etc/ch-routing-engine/config.json

# Expose the HTTP API port
EXPOSE 8080

# Default: run the routing server
ENTRYPOINT ["ch-server"]
CMD ["/etc/ch-routing-engine/config.json"]
