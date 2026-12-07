# Provenance

This mirror is generated from public googlesource repositories. Nothing here is
original work; it exists so research agents have a clonable, self-contained
copy of exactly what ships in Chromium.

## Source of truth

- Upstream repository:
  https://chromium.googlesource.com/chromium/third_party/ffmpeg
  (chromium's fork of ffmpeg, pinned by `chromium/src` as `third_party/ffmpeg`)
- Full mirror (all history): branch `chromium-fork-master`
  = upstream `master` at mirror time.

## Pinned revision (branch `main`)

- ffmpeg revision: `6c7ee778ffcc6c587806677d7d6b7e1c901409d9`
  - subject: `[ffmpeg] Regenerate configs without Symphonia-handled audio decoders`
  - ffmpeg version ident: `8.0.git` / `git-2026-12-03-6c7ee77`
- Pinned by `chromium/src` main `DEPS` entry `'ffmpeg_revision'`:
  - chromium/src commit at mirror time:
    `c390d885d7c2fd5e6534a1a4fc5de7266b38fc60`
  - DEPS query:
    https://chromium.googlesource.com/chromium/src/+/refs/heads/main/DEPS
- `main` = the pin commit + documentation-only commits
  (`git log main` shows them; the parent of the first doc commit is the pin).
- Mirrored / documented: 2026-12-07.

## Prebuilt runtimes (`pre_builts/`)

- Built by: heicfast/build workflow *"Build FFmpeg Security Runtimes"*,
  run [47816490718](https://github.com/heicfast/build/actions/runs/47816490718)
  (2026-12-07).
- Source: exactly this repository's pin,
  `6c7ee778ffcc6c587806677d7d6b7e1c901409d9` (verified per build:
  `pre_builts/*/build-info/FFMPEG_COMMIT.txt`).
- Configuration: chromium's published `Chrome/linux/x64` configure line,
  replayed verbatim; component parity machine-verified against
  `chromium/config/Chrome/linux/x64/` - the only additions are the
  PoC-driving CLIs and their hard dependencies, which sit after
  demux/parse/decode. Proof per build:
  `pre_builts/*/build-info/CHROMIUM_CONFIG_INFO.txt`.
- Platform: `ubuntu:25.04` container (glibc 2.41), clang 20.1.2, x86-64,
  static libraries. Variants: `release`, `asan-ubsan`, `ubsan-strict`
  (matrix and usage: `pre_builts/README.md`).
- Integrity: `pre_builts/SHA256SUMS.txt` (workflow artifact checksums +
  sha256 of every committed binary/library).

## Notable included fixes (do not re-report)

- `ae11d2ba5c835b822a61d6a99eeb853ca30d41d8` - "Prevent invalid value being
  written in error case" (mov.c CENC `per_sample_iv_size`
  write-before-validate heap overflow, chromium issue 481152738; fixed
  February 2026). Verified ancestor of the pin above.

## Re-sync procedure (when chromium rolls ffmpeg)

```bash
git fetch https://chromium.googlesource.com/chromium/third_party/ffmpeg master
# resolve the current DEPS pin:
curl -s "https://chromium.googlesource.com/chromium/src/+/refs/heads/main/DEPS?format=TEXT" \
  | base64 -d | grep ffmpeg_revision
# rebase/reset the doc commits in main onto that revision, update this file,
# then push. Also re-run the heicfast/build workflow so the runtimes match
# (dispatch it with ffmpeg_ref=<new pin> to keep source and pre_builts in
# lockstep), download the three artifacts, and replace pre_builts/ +
# SHA256SUMS.txt with the new runtimes.
```

The heicfast/build artifacts always record the revision they were built from
in `build-info/FFMPEG_COMMIT.txt` - when in doubt, trust that file over this one.
