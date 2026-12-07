/*
 * demux_decode.c - file-based PoC replay harness for the ffmpeg_chr runtimes.
 *
 * Opens a media file through libavformat, finds the first video (or audio)
 * stream, and runs the full demux -> parse -> decode loop over it, the same
 * pipeline Chrome drives from the renderer. Use this as the skeleton for
 * file-shaped PoCs; use avio_decode.c when you need the non-seekable
 * (Chrome streaming) AVIO path.
 *
 * Build:  source ../env.sh && ffpoc demux_decode demux_decode.c
 *    or:  make -C harness (BUILD=release|asan-ubsan|ubsan-strict)
 * Usage:  demux_decode <input-media> [max_packets]
 *
 * Exit codes: 0 = decoded without incident (watch stderr for sanitizer
 * reports - they abort the process themselves), 1 = usage, 2/3/4/5 = ffmpeg
 * API rejected the input (that is a *demux-level rejection*, which is also
 * useful signal when triaging a PoC).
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

static void fferr(const char *what, int rc)
{
    char msg[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(rc, msg, sizeof(msg));
    fprintf(stderr, "[!] %s failed: %s\n", what, msg);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <input-media> [max_packets]\n", argv[0]);
        return 1;
    }
    const long max_packets = (argc > 2) ? strtol(argv[2], NULL, 0) : 1L << 20;

    av_log_set_level(AV_LOG_INFO);

    /* --- demux ------------------------------------------------------- */
    AVFormatContext *ic = NULL;
    int ret = avformat_open_input(&ic, argv[1], NULL, NULL);
    if (ret < 0) { fferr("avformat_open_input", ret); return 2; }

    if ((ret = avformat_find_stream_info(ic, NULL)) < 0) {
        fferr("avformat_find_stream_info", ret);
        avformat_close_input(&ic);
        return 3;
    }
    printf("[+] format='%s' nb_streams=%u\n", ic->iformat->name, ic->nb_streams);

    int best = av_find_best_stream(ic, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (best < 0)
        best = av_find_best_stream(ic, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (best < 0) {
        fprintf(stderr, "[!] no video/audio stream found\n");
        avformat_close_input(&ic);
        return 4;
    }
    AVStream *st = ic->streams[best];
    printf("[+] stream #%d: codec=%s media=%s\n", best,
           avcodec_get_name(st->codecpar->codec_id),
           av_get_media_type_string(st->codecpar->codec_type));

    /* --- decode ------------------------------------------------------ */
    const AVCodec *dec = avcodec_find_decoder(st->codecpar->codec_id);
    AVCodecContext *dc = NULL;
    if (dec) {
        dc = avcodec_alloc_context3(dec);
        if (!dc) { fprintf(stderr, "[!] avcodec_alloc_context3 OOM\n"); return 5; }
        if ((ret = avcodec_parameters_to_context(dc, st->codecpar)) < 0) {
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

    /* --- demux/decode loop -------------------------------------------- */
    AVPacket *pkt = av_packet_alloc();
    AVFrame  *frm = av_frame_alloc();
    long packets = 0, frames = 0, decode_errors = 0;

    while (packets < max_packets && (ret = av_read_frame(ic, pkt)) >= 0) {
        packets++;
        printf("[pkt %ld] stream=%d size=%d pos=%" PRId64 " flags=%#x\n",
               packets, pkt->stream_index, pkt->size, pkt->pos, pkt->flags);

        if (dc && pkt->stream_index == best) {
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

    /* flush the decoder */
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
    avformat_close_input(&ic);
    return 0;
}
