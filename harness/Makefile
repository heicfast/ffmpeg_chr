# ---------------------------------------------------------------------------
# ffmpeg_chr - PoC harness build against pre_builts/ runtimes
#
#   make                                   compile examples (BUILD=asan-ubsan)
#   make examples BUILD=release            compile examples against release
#   make poc POC=../poc/mine.c             compile an arbitrary PoC source
#        (extra sources: EXTRA_SRC=../poc/helper.c ; rename: NAME=mypoc)
#   make run [EXAMPLE=demux_decode] [ARGS=samples/tiny.wav]
#   make check                             compile + smoke-test one build
#   make check-all                         ... all three runtimes
#   make clean
#
# BUILD in: release | asan-ubsan (default) | ubsan-strict
# The sanitizer flags below mirror exactly how each runtime was compiled
# by the heicfast/build workflow (see pre_builts/README.md).
# ---------------------------------------------------------------------------

BUILDS  := release asan-ubsan ubsan-strict
BUILD   ?= asan-ubsan
ROOT    := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
PREFIX  := $(ROOT)/pre_builts/$(BUILD)

CC      := $(or $(shell command -v clang 2>/dev/null),$(shell command -v cc 2>/dev/null))

EXAMPLES := demux_decode avio_decode
EXAMPLE  ?= demux_decode
SAMPLE   ?= samples/tiny.wav

BASE_CFLAGS := -O1 -g -fno-omit-frame-pointer -Wall -Wextra
INCLUDES    := -I$(PREFIX)/include
# link order matters: avformat -> avcodec -> avutil
# (no external deps: chromium's ffmpeg config disables zlib/bzlib/iconv)
LIBS        := -L$(PREFIX)/lib -lavformat -lavcodec -lavutil -lm -pthread

ifeq ($(BUILD),asan-ubsan)
  SAN_CFLAGS  := -fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow
  SAN_LDFLAGS := -fsanitize=address,undefined,signed-integer-overflow,float-cast-overflow
else ifeq ($(BUILD),ubsan-strict)
  SAN_CFLAGS  := -fsanitize=undefined,signed-integer-overflow,float-cast-overflow -fno-sanitize-recover=all
  SAN_LDFLAGS := -fsanitize=undefined,signed-integer-overflow,float-cast-overflow
else ifeq ($(BUILD),release)
  SAN_CFLAGS  :=
  SAN_LDFLAGS :=
else
  $(error BUILD must be one of: release asan-ubsan ubsan-strict)
endif

CFLAGS  := $(BASE_CFLAGS) $(SAN_CFLAGS) $(INCLUDES)
LDFLAGS := $(SAN_LDFLAGS)

OUTDIR := build/$(BUILD)
BINS   := $(EXAMPLES:%=$(OUTDIR)/%)

SANENV := ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:halt_on_error=1:symbolize=1:allocator_may_return_null=1 \
          UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1

.SUFFIXES:
.PHONY: all examples poc run check check-all clean help
.DEFAULT_GOAL := all

all: $(BINS)

examples: all

$(OUTDIR):
	mkdir -p $@

$(OUTDIR)/%: %.c | $(OUTDIR)
	$(CC) $(CFLAGS) $< $(LDFLAGS) $(LIBS) -o $@

poc:
	@test -n "$(POC)" || { echo "usage: make poc POC=path/to/poc.c [BUILD=$(BUILD)] [NAME=out-name] [EXTRA_SRC=more.c ...]"; exit 2; }
	@mkdir -p $(OUTDIR)
	$(CC) $(CFLAGS) $(POC) $(EXTRA_SRC) $(LDFLAGS) $(LIBS) -o $(OUTDIR)/$(if $(NAME),$(NAME),$(notdir $(basename $(POC))))

run: all
	$(SANENV) $(OUTDIR)/$(EXAMPLE) $(ARGS)

check: all
	@set -e; \
	echo "== [$(BUILD)] pre_builts/$(BUILD)/bin/ffmpeg"; \
	$(SANENV) $(PREFIX)/bin/ffmpeg -version >/dev/null; \
	echo "   ok: runtime binary executes"; \
	for e in $(EXAMPLES); do \
	  echo "== [$(BUILD)] $$e $(SAMPLE)"; \
	  $(SANENV) $(OUTDIR)/$$e $(SAMPLE) >/dev/null; \
	  echo "   ok: $$e finished"; \
	done

check-all:
	@for b in $(BUILDS); do \
	  $(MAKE) --no-print-directory check BUILD=$$b || exit 1; \
	done

clean:
	rm -rf build

help:
	@echo "targets: all | examples | poc POC=file.c | run | check | check-all | clean"
	@echo "vars   : BUILD={release|asan-ubsan|ubsan-strict} EXAMPLE={demux_decode|avio_decode} ARGS=..."
