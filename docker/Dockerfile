# syntax=docker/dockerfile:1
# Multi-stage build: compile Drogon and erp-server, then ship a slim runtime image.

FROM node:22-bookworm-slim AS web
WORKDIR /src/web
COPY web/package.json web/package-lock.json web/.npmrc ./
RUN npm ci
COPY web ./
RUN npm run build

FROM ubuntu:24.04 AS build
ARG DROGON_VERSION=v1.9.10
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake git ca-certificates \
        libjsoncpp-dev uuid-dev zlib1g-dev libssl-dev libpq-dev libbrotli-dev \
        libargon2-dev libgtest-dev \
    && apt-get clean
RUN git clone --depth 1 --branch ${DROGON_VERSION} --recurse-submodules --shallow-submodules \
        https://github.com/drogonframework/drogon /src/drogon \
    && cmake -S /src/drogon -B /src/drogon/build -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_EXAMPLES=OFF -DBUILD_CTL=OFF -DBUILD_ORM=ON -DBUILD_POSTGRESQL=ON \
        -DBUILD_MYSQL=OFF -DBUILD_SQLITE=OFF -DBUILD_REDIS=OFF -DBUILD_TESTING=OFF \
    && cmake --build /src/drogon/build -j"$(nproc)" \
    && cmake --install /src/drogon/build

WORKDIR /src/erp
COPY CMakeLists.txt ./
COPY server ./server
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build -j"$(nproc)" \
    && ./build/server/erp_core_tests \
    && cmake --install build --prefix /opt/erp

FROM ubuntu:24.04 AS runtime
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        libjsoncpp25 libuuid1 zlib1g libssl3t64 libpq5 libbrotli1 libargon2-1 \
        ca-certificates curl \
    && apt-get clean \
    && useradd --system --uid 10001 --no-create-home erp
COPY --from=build /opt/erp/bin/erp-server /usr/local/bin/erp-server
COPY --from=web /src/web/dist /opt/erp/web
ENV ERP_WEB_ROOT=/opt/erp/web
USER erp
EXPOSE 8080
HEALTHCHECK --interval=15s --timeout=3s --retries=5 \
    CMD curl -fsS http://localhost:8080/api/v1/health || exit 1
ENTRYPOINT ["/usr/local/bin/erp-server"]
