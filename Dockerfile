# 在树莓派上运行 docker compose run --rm --build pipeline
# 单独构建开发环境时使用 docker build --platform linux/arm64 --target dev -t vvision-dev .

FROM ubuntu:24.04 AS dev

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        cmake \
        g++ \
        libopencv-core-dev \
        libspdlog-dev \
        libyaml-cpp-dev \
        ninja-build \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
ENV CMAKE_GENERATOR=Ninja \
    CMAKE_BUILD_PARALLEL_LEVEL=2

FROM dev AS build

COPY CMakeLists.txt ./
COPY include/ include/
COPY src/ src/

# 内存较小的树莓派可用 --build-arg BUILD_JOBS=1 降低编译并行度。
ARG BUILD_JOBS=2
RUN cmake -S . -B build \
        -DCMAKE_BUILD_TYPE=MinSizeRel \
        -DBUILD_TESTING=OFF \
    && cmake --build build --target pipeline_demo --parallel "${BUILD_JOBS}" \
    && strip --strip-unneeded build/pipeline_demo

FROM ubuntu:24.04 AS runtime

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        libopencv-core406t64 \
        libspdlog1.12 \
        libyaml-cpp0.8 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=build /workspace/build/pipeline_demo ./
COPY config.yaml ./

USER 10001:10001
ENTRYPOINT ["/app/pipeline_demo"]
CMD ["/app/config.yaml"]
