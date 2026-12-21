FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    cmake g++ make pkg-config libbotan-2-dev
WORKDIR /src
COPY CMakeLists.txt .
COPY include include
COPY src src
COPY tests tests
WORKDIR /build
RUN cmake -S /src -B . -DCMAKE_BUILD_TYPE=Release && \
    cmake --build . -j2 --target sync_demo resume_demo conflict_demo \
        chunking_tests manifest_tests recovery_tests conflict_tests && \
    ctest --output-on-failure
ENTRYPOINT ["/build/sync_demo"]
