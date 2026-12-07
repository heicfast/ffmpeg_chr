# pre_builts/ - chromium-configuration ffmpeg runtimes, ready to run

Three prebuilt ffmpeg runtimes of **this exact repository** (chromium's
ffmpeg fork, revision
[`6c7ee778ffcc6c587806677d7d6b7e1c901409d9`](../PROVENANCE.md)), compiled by
the [heicfast/build](https://github.com/heicfast/build) workflow
(*Build FFmpeg Security Runtimes*, run
[#47816490718](https://github.com/heicfast/build/actions/runs/47816490718),
2026-12-07) with **chromium's exact published Chrome/linux/x64 build
configuration** - the same configure line chromium itself used, replayed
verbatim and machine-verified against the config committed in
`../chromium/config/Chrome/linux/x64/` (component set identical; the only
additions are the PoC-driving CLI and its hard requirements, all of which
sit *after* demux/parse/decode in the pipeline).

Build platform: `ubuntu:25.04` container, **glibc 2.41**, clang 20.1.2,
linux x86-64, static libraries.

| directory | compiler | instrumentation | use for |
| --- | --- | --- | --- |
| `release/` | clang 20, `-O2 -g -fno-omit-frame-pointer` | none | functionality checks, clean-room reproduction, perf |
| `asan-ubsan/` | clang 20, `-O1 -g3` + `-fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow` | ASan + UBSan (recovering) | **primary PoC triage** - heap-buffer-overflow / UAF / OOB reads+writes, signed overflow, float-cast |
| `ubsan-strict/` | clang 20, `-O1 -g3` + `-fsanitize=undefined,signed-integer-overflow,float-cast-overflow -fno-sanitize-recover=all` | UBSan (abort on first hit) | UB-only PoCs: silent-UB triage without ASan noise |

All three ship the same **enabled component set** (93 components - chromium's
shipped set): demuxers `ogg matroska wav flac mp3 mov aac`, decoders
`aac h264`, parsers `aac flac h264 mpegaudio vp9`, protocols `file pipe`,
plus the harness additions (`ffmpeg`/`ffprobe` CLIs, `avfilter`,
`swresample`, `aresample` filter, `null` muxer, `wrapped_avframe` +
`pcm_s16le` encoders). Ground truth per build: `build-info/config.h` +
`build-info/config_components.h`; the parity proof against chromium's
committed config: `build-info/CHROMIUM_CONFIG_INFO.txt`.

## Requirements

* linux x86-64, **glibc >= 2.41** (Ubuntu 25.04+, Debian 13+; the binaries
  and libraries were linked against glibc 2.41)
* ASan runtime is **statically linked** into the asan-ubsan binaries - no
  extra runtime libs needed
* for compiling your own harnesses: `clang` (preferred - matches the
  runtimes) or `gcc`, `make`. No ffmpeg dev packages needed - headers are in
  `<build>/include/`, libraries in `<build>/lib/`.
* other distros / older glibc: use the `../Dockerfile` (ubuntu:25.04) or a
  ubuntu:25.04 container

## Quick start - tier 1: CLIs, zero compilation

```bash
cd ffmpeg_chr                 # this repository
source env.sh                 # active runtime = asan-ubsan; also: source env.sh release
ffmpeg -version | head -1     # git-2026-12-03-6c7ee77 ... = the chromium pin
```

PoC replay (seekable, local file - like a fully-buffered Chrome media stack):

```bash
ffprobe -v trace poc.mp4
ffprobe -show_frames -show_packets poc.mp4
ffmpeg -v trace -i poc.mp4 -f null -
```

PoC replay (**non-seekable**, `seekable=0` AVIO - mirrors Chrome's streaming
path through MultiBufferDataSource, which CENC/senc-class PoCs target;
moov must precede mdat):

```bash
cat poc.mp4 | ffmpeg -v trace -i pipe:0 -f null -
cat poc.mp4 | ffprobe -v trace -show_packets pipe:0
```

Switch runtimes: `ffbuild_use release` / `ffbuild_use ubsan-strict`.
Sanitizer defaults (leak detection off, abort on first error) are exported
by `env.sh`; override with `ASAN_OPTIONS=...` / `UBSAN_OPTIONS=...`.

Per-build standalone form (works without env.sh):

```bash
cd pre_builts/asan-ubsan && source ./RUN_ENV.sh && ./bin/ffmpeg -version
```

## Quick start - tier 2: link your own harness against the static libs

```bash
source env.sh                                   # asan-ubsan active
ffpoc /tmp/poc harness/demux_decode.c           # compile an example
/tmp/poc poc.mp4                                 # run it
```

`ffpoc <out> <src.c> [more sources/flags]` compiles against the ACTIVE
runtime with matching sanitizer instrumentation. The raw form, if you want
to see exactly what it does:

```bash
clang -O1 -g -fno-omit-frame-pointer \
  -fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow \
  -I pre_builts/asan-ubsan/include my_poc.c \
  -L pre_builts/asan-ubsan/lib \
  -lavformat -lavcodec -lavutil -lm -pthread \
  -fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow \
  -o my_poc
```

(No external library deps: chromium's config disables zlib/bzlib/iconv.
`-latomic` only if your toolchain demands it - x86-64 normally does not.)

Or via make, for any runtime:

```bash
make -C harness all BUILD=release
make -C harness run BUILD=asan-ubsan EXAMPLE=avio_decode ARGS=poc.mp4
make -C harness poc BUILD=ubsan-strict POC=poc/mine.c
make -C harness check-all        # compile + smoke-test everything, all runtimes
```

Reference harnesses in `harness/`:

* `demux_decode.c` - file-based full demux->parse->decode loop
* `avio_decode.c` - in-memory, **non-seekable** custom AVIOContext replay
  (Chrome streaming semantics; prints whether the input context ended up
  `AVFMTCTX_UNSEEKABLE`) - use this for CENC/senc and moov-ordering PoCs

## Layout of each build

```
<pre_builts>/<name>/
├── bin/            ffmpeg, ffprobe   (asan/ubsan builds: + videogen)
├── include/        libavcodec/ libavformat/ libavfilter/ libavutil/ libswresample/
├── lib/            libavcodec.a libavformat.a libavfilter.a libavutil.a
│                   libswresample.a + pkgconfig/*.pc
├── build-info/     FFMPEG_COMMIT.txt CHROMIUM_CONFIG_INFO.txt config.h
│                   config_components.h config.log config.mak config.sh
├── README_RUN.txt  per-build usage notes (CLI tier)
├── RUN_ENV.sh      standalone env for this build
└── src-snippets/   the source files most PoC work touches (mov.c,
                    matroskadec.c, id3v2.c, ...) - for quick reference;
                    the full tree is the repository itself
```

`libavfilter`/`libswresample` exist because the ffmpeg CLI harness requires
them; they are not part of chromium's shipped set (see
`CHROMIUM_CONFIG_INFO.txt` for the whitelist). Everything else matches
chromium byte-for-config-byte.

## Integrity

`SHA256SUMS.txt` in this directory holds the checksums of the original
workflow artifacts (as provenance comments) and of every binary and library
committed under `pre_builts/`. Verify a clone from the repository root:

```bash
sha256sum -c pre_builts/SHA256SUMS.txt
```

Alternate bulk downloads of the same bits (same workflow run):
release: https://sendit.sh/7CalO/GiF9j.zip -
asan-ubsan: https://sendit.sh/5-8JA/OoVFV.zip -
ubsan-strict: https://sendit.sh/tjZE2/ZW9kB.zip

## Notes for PoC work

* A sanitizer report in these runtimes means the bug is real in code that
  ships in Chrome with the exact config users run - but it is not yet proof
  of browser reachability. Always confirm on a full chromium ASan build
  (`is_asan=true`), which adds Chrome's own AVIO feeding, threading and
  PartitionAlloc on top.
* A finding that reproduces ONLY with `AVIO_SEEKABLE_NORMAL` but not through
  the non-seekable path (`pipe:0` / `avio_decode.c`) may still be reachable
  in Chrome for fully-buffered (data: URI / cached) media.
* `videogen` (asan/ubsan builds) is ffmpeg's own test pattern generator,
  handy to produce valid reference frames when building mutated PoCs.
* When chromium rolls its ffmpeg pin, re-run the workflow and replace this
  directory; the revision in `build-info/FFMPEG_COMMIT.txt` must always
  match the repository's pin (see `../PROVENANCE.md`).
