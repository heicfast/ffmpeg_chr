Build: ubsan-strict
Commit: 6c7ee778ffcc6c587806677d7d6b7e1c901409d9
ffmpeg-source-repo: https://chromium.googlesource.com/chromium/third_party/ffmpeg.git (chromium fork of ffmpeg)
chromium-src: https://chromium.googlesource.com/chromium/src.git
chromium-src-commit: 960a052bc4b1c99a6ebaf088e7d05b5d228a138a
ffmpeg-release: 8.0.git

Source: chromium fork of ffmpeg (third_party/ffmpeg of chromium/src),
revision pinned by chromium/src main DEPS (see build-info/).
Configuration: identical to chromium's shipped
Chrome/linux/x64 ffmpeg build configuration
(see build-info/CHROMIUM_CONFIG_INFO.txt for the parity proof),
plus a CLI harness (ffmpeg/ffprobe, file protocol, null output)
that does not alter the demux/parse/decode component set.

Usage:
  cd ubsan-strict
  source ./RUN_ENV.sh
  ./bin/ffmpeg -version
  ./bin/ffprobe -version

PoC replay (seekable, local file):
  ./bin/ffprobe -v trace poc.mp4
  ./bin/ffprobe -show_frames -show_packets poc.mp4
  ./bin/ffmpeg -v trace -i poc.mp4 -f null -

PoC replay (non-seekable, seekable=0 AVIO - mirrors Chrome's
streaming path via MultiBufferDataSource, which CENC/senc-class
PoCs target; moov must precede mdat):
  cat poc.mp4 | ./bin/ffmpeg -v trace -i pipe:0 -f null -
  cat poc.mp4 | ./bin/ffprobe -v trace -show_packets pipe:0

Static-analysis pairing:
  Source mirror of this exact ffmpeg fork/revision:
    https://github.com/heicfast/ffmpeg_chr
  The revision these binaries were built from is recorded in
  build-info/FFMPEG_COMMIT.txt; the component set compiled in
  (what ships in chromium) is in build-info/config.h and
  build-info/config_components.h.

Final confirmation of a finding should always be done on a full
chromium asan build (is_asan=true); these runtimes exist for
fast PoC triage with chromium's exact ffmpeg configuration.

Common tests:
  ./bin/ffprobe -v trace poc.oma
  ./bin/ffprobe -v trace matroska_nan.mkv
  ./bin/ffprobe -v error cmov_oom.mp4
