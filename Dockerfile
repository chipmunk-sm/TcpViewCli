FROM ubuntu:24.04 AS build

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential cmake libncurses-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY CMakeLists.txt ./
COPY src ./src
COPY tests ./tests
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTCPVIEW_WERROR=ON -DTCPVIEW_TESTS=ON \
    && cmake --build build -j"$(nproc)" \
    && ctest --test-dir build --output-on-failure

FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
    && apt-get install -y --no-install-recommends libncursesw6 netbase whois \
    && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/build/tcpview-cli /usr/bin/tcpview-cli
ENV TERM=xterm-256color
ENTRYPOINT ["/usr/bin/tcpview-cli"]
