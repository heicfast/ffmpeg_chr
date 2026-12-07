# ffmpeg_chr - chromium's ffmpeg fork, mirrored for security research

This repository is a mirror of
[chromium/third_party/ffmpeg](https://chromium.googlesource.com/chromium/third_party/ffmpeg)
with **full git history** (128,550 commits: all of upstream FFmpeg plus every
Chromium-specific patch). This is the *exact* ffmpeg source that ships inside
every Chromium / Chrome build (`third_party/ffmpeg` of `chromium/src`).

It is paired with prebuilt test runtimes from
[heicfast/build](https://github.com/heicfast/build) (workflow *"Build FFmpeg
Security Runtimes"*), which compile this same source with **chromium's exact
published build configuration** (see below).

## Research pipeline (what this repo is for)

1. **Static analysis here.** Clone this repo and analyze `libavformat/`,
   `libavcodec/`, `libavutil/` - focus on the *reachability-filtered* surface
   (see next section). `git log`/`git blame` work on the full history: the
   introduction commit of any suspect pattern is usually the fastest
   triage signal (e.g. an 8-year-old write-before-validate pattern).
2. **Craft a PoC** media file for the code path you found
   (MP4/mov, matroska/webm, ogg, wav, flac, mp3, ADTS aac).
3. **Triage on the heicfast/build runtimes** - prebuilt
   `release` / `asan-ubsan` / `ubsan-strict` archives built from this exact
   revision with chromium's shipped config, on glibc 2.41. They ship
   `ffmpeg`/`ffprobe` CLIs as PoC drivers, including non-seekable replay
   (`cat poc.mp4 | ./bin/ffmpeg -v trace -i pipe:0 -f null -`) which mirrors
   Chrome's streaming AVIO path (`seekable=0`).
   Each archive records its exact source revision in `build-info/FFMPEG_COMMIT.txt`.
4. **Confirm on a full chromium ASan build** (`is_asan=true`) - the final
   authority for browser reachability, since Chrome adds its own AVIO feeding,
   threading and PartitionAlloc on top.

## CRITICAL: what is actually compiled into Chrome

This repository contains ALL of upstream FFmpeg, but Chromium compiles only a
tiny subset of it. A bug in a disabled component is **NOT** reachable in
Chrome. Before chasing any finding, check the pregenerated published config:

```
chromium/config/Chrome/linux/x64/config_components.h
```

Chrome's shipped set (Chrome branding, linux/x64, at this pin):

| Kind | Enabled set |
| --- | --- |
| Libraries | avutil, avcodec, avformat |
| Demuxers | ogg, matroska, wav, flac, mp3, mov, aac |
| Decoders | aac, h264 |
| Parsers | vp9, aac, h264 |

(Chromium OSS builds - `chromium/config/Chromium/...` - drop the proprietary
decoders; Chrome branding is the superset and what ships to users.)

In practice the reachable attack surface is:
* `libavformat/mov.c` (MP4: moov/trak/stbl atom tree, and the whole
  CENC path - `tenc`/`senc`/`pssh`/`saiz`/`saio` atoms),
  `libavformat/matroskadec.c`, `libavformat/oggparse*.c`, `libavformat/wavdec.c`,
  `libavformat/flacdec.c`, `libavformat/mp3dec.c`, `libavformat/aacdec.c`,
  plus shared infra (`aviobuf.c`, `utils.c`, `id3v2.c`, ...).
* `libavcodec/h264dec.c` and the whole h264 parse/decode DAG,
  `libavcodec/aacdec*.c` / `aac_parser.c`, `libavcodec/vp9*.c` (parser only).
* `libavutil/` core used by all of the above (buffers, dicts, rationals, ...).

### Target bug class (example, now fixed)

The archetype for this pipeline: chromium issue 481152738 - heap-buffer-overflow
WRITE in `mov_read_sample_encryption_info()` (`libavformat/mov.c`), caused by
`mov_read_tenc()` writing `per_sample_iv_size` into the stream context *before*
validating it (write-before-validate). Attacker-controlled 244-byte write past a
16-byte `av_mallocz()` IV buffer, triggered from the renderer by a `<video>`
tag with zero user interaction. Fixed in this fork by commit `ae11d2ba5c8`
(February 2026), which **is included** in this pin - do not re-report it, but
the same pattern family (persist-on-error state, atom-size arithmetic,
subsample/encryption-index handling in mov.c CENC code) remains the highest-
yield place to look. The non-seekable streaming path is the most interesting
reachability path (moov-before-mdat, `seekable=0`).

## Branches

* **`main`** - the ffmpeg revision pinned by `chromium/src` main `DEPS`
  (`ffmpeg_revision`) **plus this documentation**. This matches the revision
  the heicfast/build CI runtimes are built from (each artifact's
  `build-info/FFMPEG_COMMIT.txt` is the ground truth).
* **`chromium-fork-master`** - the true tip of chromium's ffmpeg fork (what
  chromium rolls next); full faithful mirror including history.
* Upstream also carries `sushi-*` roll branches (not mirrored; they are
  snapshots of intermediate rolls).

See `PROVENANCE.md` for the exact revisions and the re-sync procedure.

## Licensing

FFmpeg is LGPL-2.1-or-later (see `COPYING.LGPLv2.1`, `LICENSE.md`,
`CREDITS.chromium`). This mirror carries the upstream license files verbatim;
the documentation files added on `main` are also fine to redistribute.

Upstream FFmpeg's own README is preserved at `FFMPEG_UPSTREAM_README.md`.
