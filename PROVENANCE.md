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
# then push. Also re-run the heicfast/build workflow so the runtimes match.
```

The heicfast/build artifacts always record the revision they were built from
in `build-info/FFMPEG_COMMIT.txt` - when in doubt, trust that file over this one.
