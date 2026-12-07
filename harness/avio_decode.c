/*
 * avio_decode.c - in-memory, NON-SEEKABLE PoC replay harness.
 *
 * Slurps a media file into memory and feeds it to libavformat through a
 * custom AVIOContext with NO seek callback - the same AVIO shape Chrome uses
 * for streaming media (MultiBufferDataSource behind FFmpegURLLoader,
 * seekable=0). CENC / senc-class PoCs and moov-before-mdat edge cases are
 * reachable only through this non-seekable path, exactly like in the
 * browser.
 *
 * Build:  source ../env.sh && ffpoc avio_decode avio_decode.c
 *    or:  make -C harness (BUILD=release|asan-ubsan|ubsan-strict)
 * Usage:  avio_decode <input-media> [max_packets] [seekable 0|1]
 *         (default seekable=0 - Chrome streaming semantics)
 *
 * Exit codes: as in demux_decode.c.
 *
 * To the extent this file is copyrightable, it is released under the same
 * LGPL-2.1-or-later terms as the ffmpeg source in this repository.
 */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>

/* --- in-memory byte source shared by the callbacks ---------------------- */
static uint8_t *g_data;
static size_t   g_len, g_pos;

static int read_packet(void *opaque, uint8_t *buf, int buf_size)
{
    (void)opaque;
    size_t avail = g_len - g_pos;
    size_t n = (size_t)buf_size < avail ? (size_t)buf_size : avail;
    if (n == 0)
        return AVERROR_EOF;
    memcpy(buf, g_data + g_pos, n);
    g_pos += n;
    return (int)n;
}

static int64_t seek_packet(void *opaque, int64_t offset, int whence)
{
    (void)opaque;
    int64_t pos = -1;
    switch (whence) {
    case SEEK_SET: pos = offset;               break;
    case SEEK_CUR: pos = (int64_t)g_pos + offset; break;
    case SEEK_END: pos = (int64_t)g_len + offset; break;
    case AVSEEK_SIZE: return (int64_t)g_len;
    default: return AVERROR(EINVAL);
    }
    if (pos < 0 || (uint64_t)pos > g_len)
        return AVERROR(EIO);
    g_pos = (size_t)pos;
    return pos;
}

static void fferr(const char *what, int rc)
{
    char msg[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(rc, msg, sizeof(msg));
    fprintf(stderr, "[!] %s failed: %s\n", what, msg);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <input-media> [max_packets] [seekable 0|1]\n", argv[0]);
        return 1;
    }
    const long   max_packets = (argc > 2) ? strtol(argv[2], NULL, 0) : 1L << 20;
    const int    want_seek   = (argc > 3) ? atoi(argv[3]) : 0;

    av_log_set_level(AV_LOG_INFO);

    /* --- slurp the PoC into memory ------------------------------------ */
    FILE *f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "[!] cannot open %s\n", argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz < 0) { fclose(f); return 1; }
    g_data = av_malloc(fsz > 0 ? fsz : 1);
    if (!g_data) { fclose(f); return 5; }
    g_len = fread(g_data, 1, fsz, f);
    fclose(f);
    g_pos = 0;
    printf("[+] loaded %zu bytes from %s (seekable=%d)\n", g_len, argv[1], want_seek);

    /* --- custom AVIO (Chrome-like) ------------------------------------ */
    const size_t avio_buf_size = 64 * 1024;  /* Chrome uses 32k/64k io buffers */
    uint8_t *avio_internal = av_malloc(avio_buf_size);
    AVIOContext *io = avio_alloc_context(avio_internal, avio_buf_size, 0, NULL,
                                         read_packet, NULL,
                                         want_seek ? seek_packet : NULL);
    if (!io) { fprintf(stderr, "[!] avio_alloc_context OOM\n"); return 5; }

    AVFormatContext *ic = avformat_alloc_context();
    if (!ic) { fprintf(stderr, "[!] avformat_alloc_context OOM\n"); return 5; }
    ic->pb = io;   /* no AVFMT_FLAG_CUSTOM_IO: ownership passes on success */

    int ret = avformat_open_input(&ic, NULL, NULL, NULL);
    if (ret < 0) {
        fferr("avformat_open_input(custom AVIO)", ret);
        avformat_close_input(&ic);
        if (io) { av_freep(&io->buffer); avio_context_free(&io); }
        av_free(g_data);
        return 2;
    }

    if ((ret = avformat_find_stream_info(ic, NULL)) < 0) {
        fferr("avformat_find_stream_info", ret);
        avformat_close_input(&ic);
        if (io) { av_freep(&io->buffer); avio_context_free(&io); }
        av_free(g_data);
        return 3;
    }
    printf("[+] format='%s' nb_streams=%u avio_seekable=%s\n", ic->iformat->name,
           ic->nb_streams,
           (io->seekable & AVIO_SEEKABLE_NORMAL)
               ? "yes" : "no (Chrome streaming semantics active)");

    int best = av_find_best_stream(ic, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (best < 0)
        best = av_find_best_stream(ic, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);

    const AVCodec *dec = NULL;
    AVCodecContext *dc = NULL;
    if (best >= 0) {
        AVStream *st = ic->streams[best];
        printf("[+] stream #%d: codec=%s media=%s\n", best,
               avcodec_get_name(st->codecpar->codec_id),
               av_get_media_type_string(st->codecpar->codec_type));
        dec = avcodec_find_decoder(st->codecpar->codec_id);
        if (dec) {
            dc = avcodec_alloc_context3(dec);
            if (!dc || (ret = avcodec_parameters_to_context(dc, st->codecpar)) < 0) {
                fferr("avcodec_parameters_to_context", ret);
                return 5;
            }
            if ((ret = avcodec_open2(dc, dec, NULL)) < 0) {
                fferr("avcodec_open2", ret);
                return 5;
            }
            printf("[+] decoder opened: %s\n", dec->name);
        } else {
            printf("[i] no decoder enabled for this codec in the chromium set "
                   "(demux-only replay)\n");
        }
    } else {
        printf("[i] no video/audio stream - demux-only replay\n");
    }

    /* --- demux/decode loop over the custom AVIO ------------------------ */
    AVPacket *pkt = av_packet_alloc();
    AVFrame  *frm = av_frame_alloc();
    long packets = 0, frames = 0, decode_errors = 0;

    while (packets < max_packets && (ret = av_read_frame(ic, pkt)) >= 0) {
        packets++;
        printf("[pkt %ld] stream=%d size=%d pos=%" PRId64 " flags=%#x\n",
               packets, pkt->stream_index, pkt->size, pkt->pos, pkt->flags);

        if (dc && best >= 0 && pkt->stream_index == best) {
            ret = avcodec_send_packet(dc, pkt);
            if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF) {
                decode_errors++;
                fferr("avcodec_send_packet", ret);
            }
            while (ret >= 0) {
                ret = avcodec_receive_frame(dc, frm);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
                    break;
                if (ret < 0) {
                    decode_errors++;
                    fferr("avcodec_receive_frame", ret);
                    break;
                }
                frames++;
                av_frame_unref(frm);
            }
        }
        av_packet_unref(pkt);
    }
    if (ret < 0 && ret != AVERROR_EOF)
        fferr("av_read_frame", ret);

    if (dc) {
        avcodec_send_packet(dc, NULL);
        while (avcodec_receive_frame(dc, frm) >= 0) {
            frames++;
            av_frame_unref(frm);
        }
    }

    printf("[+] done: %ld packets read, %ld frames decoded, %ld decode errors\n",
           packets, frames, decode_errors);

    av_frame_free(&frm);
    av_packet_free(&pkt);
    avcodec_free_context(&dc);

    /* AVIOContext given via pb (without AVFMT_FLAG_CUSTOM_IO) is ours to
     * free, mirroring ffmpeg's doc/examples/avio_read_callback.c. Note the
     * internal buffer pointer may have been reallocated by libavformat. */
    avformat_close_input(&ic);
    if (io) { av_freep(&io->buffer); avio_context_free(&io); }
    av_free(g_data);
    return 0;
}
