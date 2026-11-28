ARG TOOLCHAIN_BASE=toolchain
FROM public.ecr.aws/docker/library/python:3.12-slim@sha256:5e2bdb1b0d542d5039cffb8181c65930093949194a65c365dfb1b0fe13a4fa5b AS toolchain
RUN apt-get update && apt-get install -y --no-install-recommends git g++ ca-certificates && rm -rf /var/lib/apt/lists/*
RUN pip install --no-cache-dir platformio==6.1.19
WORKDIR /firmware
COPY platformio.ini ./
RUN pio pkg install

FROM ${TOOLCHAIN_BASE} AS build
COPY platformio.ini ./
COPY include ./include
COPY src ./src
COPY tests ./tests
COPY levels ./levels
COPY tools ./tools
RUN python tools/generate_levels.py
RUN g++ -std=c++11 -Wall -Wextra -Werror -I include tests/core.cpp src/core/*.cpp -o /tmp/echo-core-check && /tmp/echo-core-check
RUN g++ -std=c++11 -Wall -Wextra -Werror -I include tests/gravity.cpp src/game/GravityShift.cpp src/game/GravityLevels.cpp -o /tmp/gravity-check && /tmp/gravity-check
RUN g++ -std=c++11 -Wall -Wextra -Werror -DECHO_STORAGE_HOST -I tests/storage-stubs -I include tests/storage.cpp src/hal/ProgressStore.cpp src/game/GravityShift.cpp src/game/GravityLevels.cpp -o /tmp/storage-check && /tmp/storage-check
RUN g++ -std=c++11 -Wall -Wextra -Werror -I include tests/interaction.cpp src/core/*.cpp -o /tmp/interaction-check && /tmp/interaction-check
RUN g++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -I include tests/stability.cpp src/core/*.cpp src/game/GravityShift.cpp src/game/GravityLevels.cpp -o /tmp/stability-check && /tmp/stability-check
RUN g++ -std=c++11 -Wall -Wextra -Werror -I include -I .pio/libdeps/seeed_wio_terminal/ArduinoJson/src tests/cloud_connect.cpp src/core/*.cpp -o /tmp/cloud-check && /tmp/cloud-check
RUN g++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -I include tests/photo_studio.cpp src/core/*.cpp src/game/PhotoStudio.cpp -o /tmp/photo-check && /tmp/photo-check
RUN pio run
RUN mkdir /release && cp .pio/build/seeed_wio_terminal/firmware.bin .pio/build/seeed_wio_terminal/firmware.elf /release/

FROM scratch AS artifacts
COPY --from=build /release/ /
