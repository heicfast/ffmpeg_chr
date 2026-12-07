# ffmpeg_chr - self-contained research container.
#
# The prebuilt runtimes in pre_builts/ target glibc 2.41 (Ubuntu 25.04).
# This image matches that environment exactly and verifies itself at build
# time: `make -C harness check-all` compiles the example harnesses against
# all three runtimes and smoke-runs them.
#
#   docker build -t ffmpeg_chr .
#   docker run --rm -it -v "$PWD":/poc ffmpeg_chr        # use repo from host
#   docker run --rm -it ffmpeg_chr                        # or from the image
#
# Inside the container:
#   cd /ffmpeg_chr && source env.sh
#   ffpoc /tmp/poc harness/demux_decode.c
#   /tmp/poc /poc/poc.mp4

FROM ubuntu:25.04

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential clang make file ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /ffmpeg_chr
COPY . /ffmpeg_chr

# Self-verify: build & run harness examples against all three runtimes.
RUN make -C harness check-all

CMD ["/bin/bash"]
