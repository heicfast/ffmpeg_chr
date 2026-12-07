#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# ffmpeg_chr - one-command environment for PoC triage against pre_builts/
#
#   source env.sh                    # active runtime = asan-ubsan (default)
#   source env.sh release            # pick at load time
#   ffbuild_use ubsan-strict         # switch later
#   ffbuild_list                     # list runtimes
#
# What you get after sourcing:
#   $FFMPEG_SRC       this repository = chromium's ffmpeg fork (static
#                     analysis target; the *exact* source the runtimes
#                     were built from, pin in pre_builts/*/build-info/)
#   $FFMPEG_BUILD_NAME / $FFMPEG_PREFIX / $FFMPEG_INCLUDE / $FFMPEG_LIB
#   ffmpeg / ffprobe  on PATH, from the ACTIVE runtime
#   $FFMPEG_CFLAGS / $FFMPEG_LIBS    compile+link fragments for the libs
#   $FFBUILD_CC      compiler used by ffpoc (clang preferred, cc/gcc ok)
#   ffpoc            ffpoc <out> <src.c> [more srcs / flags]
#                     compile a PoC harness against the ACTIVE runtime with
#                     the matching sanitizer instrumentation
#
# Sanitizer settings mirror pre_builts/<build>/RUN_ENV.sh:
#   ASAN_OPTIONS / UBSAN_OPTIONS are preset (override by exporting before
#   sourcing if you need different behavior).
# ---------------------------------------------------------------------------

_ffchr_self="${BASH_SOURCE[0]:-$0}"
if [ "$_ffchr_self" = "$0" ]; then
    echo "env.sh must be SOURCED, not executed. Try:  source $0 [release|asan-ubsan|ubsan-strict]" >&2
    exit 1
fi

FFMPEG_CHR_ROOT="$(cd "$(dirname "$_ffchr_self")" && pwd)"
export FFMPEG_CHR_ROOT
export FFMPEG_SRC="$FFMPEG_CHR_ROOT"   # chromium ffmpeg fork source root

# --- pick a sensible default compiler (clang matches the runtimes best) ----
_ffchr_cc() {
    command -v clang 2>/dev/null || command -v cc 2>/dev/null || command -v gcc 2>/dev/null || echo cc
}

ffbuild_list() {
    local b
    for b in "$FFMPEG_CHR_ROOT"/pre_builts/*/; do
        b="${b%/}"
        [ -d "$b/lib" ] || continue
        printf '%s\n' "${b##*/}"
    done
}

ffbuild_use() {
    local b="${1:-asan-ubsan}"
    case "$b" in
        release|asan-ubsan|ubsan-strict) ;;
        *)
            echo "ffbuild_use: unknown runtime '$b' (use: release | asan-ubsan | ubsan-strict)" >&2
            return 2
            ;;
    esac

    local prefix="$FFMPEG_CHR_ROOT/pre_builts/$b"
    if [ ! -d "$prefix/lib" ]; then
        echo "ffbuild_use: $prefix/lib not found - is this a full (non-blobless) clone?" >&2
        return 1
    fi

    # drop any previous pre_builts bin dir from PATH (idempotent re-sourcing)
    local _p _newpath=""
    while IFS= read -r _p; do
        [ -n "$_p" ] || continue
        case "$_p" in
            */pre_builts/*/bin) ;;
            *) _newpath="${_newpath:+$_newpath:}$_p" ;;
        esac
    done <<< "$(printf '%s\n' "$PATH" | tr ':' '\n')"

    export FFMPEG_BUILD_NAME="$b"
    export FFMPEG_PREFIX="$prefix"
    export FFMPEG_INCLUDE="$prefix/include"
    export FFMPEG_LIB="$prefix/lib"
    export FFMPEG_CFLAGS="-I$FFMPEG_INCLUDE"
    # link order matters: avformat -> avcodec -> avutil
    export FFMPEG_LIBS="-L$FFMPEG_LIB -lavformat -lavcodec -lavutil -lm -pthread"
    export PKG_CONFIG_PATH="$FFMPEG_LIB/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export PATH="$prefix/bin:$_newpath"
    export FFBUILD_CC="$(_ffchr_cc)"

    # sanitizer / debug behavior for harnesses, mirroring how each runtime
    # itself was compiled by the heicfast/build workflow
    case "$b" in
        release)
            export FFBUILD_HARNESS_CFLAGS="-O1 -g -fno-omit-frame-pointer -Wall"
            export FFBUILD_HARNESS_LDFLAGS=""
            ;;
        asan-ubsan)
            export FFBUILD_HARNESS_CFLAGS="-O1 -g -fno-omit-frame-pointer -Wall -fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow"
            export FFBUILD_HARNESS_LDFLAGS="-fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow"
            ;;
        ubsan-strict)
            export FFBUILD_HARNESS_CFLAGS="-O1 -g -fno-omit-frame-pointer -Wall -fsanitize=undefined,signed-integer-overflow,float-cast-overflow -fno-sanitize-recover=all"
            export FFBUILD_HARNESS_LDFLAGS="-fsanitize=undefined,signed-integer-overflow,float-cast-overflow"
            ;;
    esac

    export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0:abort_on_error=1:halt_on_error=1:symbolize=1:allocator_may_return_null=1}"
    export UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}"

    if [ -z "$FFMPEG_ENV_QUIET" ]; then
        echo "[ffmpeg_chr] runtime   : $b  (switch: ffbuild_use release|asan-ubsan|ubsan-strict)"
        echo "[ffmpeg_chr] binaries  : $prefix/bin/{ffmpeg,ffprobe}  (now on PATH)"
        echo "[ffmpeg_chr] libs      : $FFMPEG_LIBS"
        echo "[ffmpeg_chr] compiler  : $FFBUILD_CC   (harness flags: $FFBUILD_HARNESS_CFLAGS)"
        echo "[ffmpeg_chr] try       : ffmpeg -version | head -1 ; ffpoc /tmp/poc harness/demux_decode.c"
    fi
}

# ffpoc <output-binary> <source.c> [more sources / extra flags...]
#   compiles a PoC/harness against the ACTIVE runtime, with the runtime's
#   sanitizer instrumentation applied to your code as well.
ffpoc() {
    if [ $# -lt 2 ]; then
        echo "usage: ffpoc <output-binary> <source.c> [more sources / extra flags...]" >&2
        echo "   active runtime: ${FFMPEG_BUILD_NAME:-<none - source env.sh first>}" >&2
        return 2
    fi
    local out="$1"
    shift
    # shellcheck disable=SC2086  # flags are intentionally word-split
    "$FFBUILD_CC" $FFMPEG_CFLAGS $FFBUILD_HARNESS_CFLAGS "$@" $FFMPEG_LIBS $FFBUILD_HARNESS_LDFLAGS -o "$out"
}

# activate (default: asan-ubsan - the primary PoC triage runtime)
case "${1:-}" in
    "")   ffbuild_use asan-ubsan ;;
    *)    ffbuild_use "$1" || return 1 ;;
esac
unset -f _ffchr_cc
