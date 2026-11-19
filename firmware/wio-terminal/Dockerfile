FROM public.ecr.aws/docker/library/python:3.12-slim@sha256:5e2bdb1b0d542d5039cffb8181c65930093949194a65c365dfb1b0fe13a4fa5b AS toolchain
RUN apt-get update && apt-get install -y --no-install-recommends git g++ ca-certificates && rm -rf /var/lib/apt/lists/*
RUN pip install --no-cache-dir platformio==6.1.19
WORKDIR /firmware
COPY platformio.ini ./
RUN pio pkg install

FROM toolchain AS build
COPY include ./include
COPY src ./src
COPY tests ./tests
RUN g++ -std=c++11 -Wall -Wextra -Werror -I include tests/core.cpp src/core/*.cpp -o /tmp/echo-core-check && /tmp/echo-core-check
RUN pio run
RUN mkdir /release && cp .pio/build/seeed_wio_terminal/firmware.bin .pio/build/seeed_wio_terminal/firmware.elf /release/

FROM scratch AS artifacts
COPY --from=build /release/ /
