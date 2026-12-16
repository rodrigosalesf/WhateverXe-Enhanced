// XePlayer local SDR decoder. FFmpeg 7.1+, libdav1d and libvpx-vp9.
// The callback borrows the AVFrame only until return. xe_pack writes active
// samples directly into locked CV planes. No staging frame or swscale pass.
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

typedef int (*XeFrame)(void *, void *, int, int, int, int, int, double);

static int dimensions(int w, int h) {
    return w >= 2 && w <= 3840 && h >= 2 && h <= 2160 && !(w & 1) && !(h & 1);
}

static int depth(const AVFrame *f) {
    return f->format == AV_PIX_FMT_YUV420P ? 8 :
           f->format == AV_PIX_FMT_YUV420P10LE ? 10 : 0;
}

// Intel little endian. Caller supplies height Y and height/2 UV rows.
int xe_pack(void *frame, void *y, int ys, void *uv, int uvs) {
    const AVFrame *f = frame;
    if (!f || !y || !uv || !dimensions(f->width, f->height) || !depth(f))
        return AVERROR(EINVAL);
    const int w = f->width, ten = depth(f) == 10;
    const int row = w * (1 + ten);
    if (ys < row || uvs < row || !f->data[0] || !f->data[1] || !f->data[2] ||
        f->linesize[0] < row || f->linesize[1] < row/2 || f->linesize[2] < row/2)
        return AVERROR(EINVAL);
    if (ten && (((uintptr_t)y | (uintptr_t)uv | ys | uvs | (uintptr_t)f->data[0] |
                 (uintptr_t)f->data[1] | (uintptr_t)f->data[2] |
                 f->linesize[0] | f->linesize[1] | f->linesize[2]) & 1))
        return AVERROR(EINVAL);
    for (size_t i = 0; i < (size_t)f->height; ++i) {
        uint8_t *dst = (uint8_t *)y + i * ys;
        const uint8_t *src = f->data[0] + i * f->linesize[0];
        if (!ten) memcpy(dst, src, row);
        else for (int j = 0; j < w; j++)
            ((uint16_t *)dst)[j] = ((const uint16_t *)src)[j] << 6;
    }
    for (size_t i = 0; i < (size_t)f->height/2; ++i) {
        uint8_t *dst = (uint8_t *)uv + i * uvs;
        const uint8_t *u = f->data[1] + i * f->linesize[1];
        const uint8_t *v = f->data[2] + i * f->linesize[2];
        if (ten) {
            for (int j = 0; j < w/2; j++) {
                ((uint16_t *)dst)[2*j] = ((const uint16_t *)u)[j] << 6;
                ((uint16_t *)dst)[2*j+1] = ((const uint16_t *)v)[j] << 6;
            }
        } else {
            for (int j = 0; j < w/2; j++) {
                dst[2*j] = u[j];
                dst[2*j+1] = v[j];
            }
        }
    }
    return 0;
}

static int unsupported(enum AVPacketSideDataType t) {
    return t == AV_PKT_DATA_DISPLAYMATRIX || t == AV_PKT_DATA_MASTERING_DISPLAY_METADATA ||
           t == AV_PKT_DATA_CONTENT_LIGHT_LEVEL || t == AV_PKT_DATA_DOVI_CONF ||
           t == AV_PKT_DATA_DYNAMIC_HDR10_PLUS;
}

static int matrix(const AVFrame *f) {
    if (!dimensions(f->width, f->height) || !depth(f) ||
        f->color_range != AVCOL_RANGE_MPEG || f->color_trc == AVCOL_TRC_SMPTE2084 ||
        f->color_trc == AVCOL_TRC_ARIB_STD_B67 || f->decode_error_flags ||
        (f->flags & (AV_FRAME_FLAG_CORRUPT | AV_FRAME_FLAG_INTERLACED)) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DISPLAYMATRIX) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DYNAMIC_HDR_PLUS) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DYNAMIC_HDR_VIVID) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DOVI_RPU_BUFFER) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DOVI_METADATA)) return 0;
    switch (f->colorspace) {
        case AVCOL_SPC_BT709: return 709;
        case AVCOL_SPC_SMPTE170M:
        case AVCOL_SPC_BT470BG: return 601;
        case AVCOL_SPC_BT2020_NCL: return 2020;
        case AVCOL_SPC_UNSPECIFIED: return f->height <= 576 ? 601 : 709;
        default: return 0;
    }
}

int xe_decode(const char *path, int threads, void *ctx, XeFrame callback) {
    struct stat info;
    if (!path || path[0] != '/' || stat(path, &info) || !S_ISREG(info.st_mode) ||
        !callback || threads < 1 || threads > 32) return AVERROR(EINVAL);
    AVFormatContext *format = NULL;
    AVCodecContext *decoder = NULL;
    AVPacket *packet = NULL;
    AVFrame *frame = NULL;
    AVDictionary *options = NULL;
    int rc, stream = -1;
    int64_t origin = 0, last = -1, count = 0;
#define REQUIRE(ok) do { if (!(ok)) { rc = AVERROR_INVALIDDATA; goto done; } } while (0)
#define TRY(expr) do { rc = (expr); if (rc < 0) goto done; } while (0)
    TRY(av_dict_set(&options, "protocol_whitelist", "file", 0));
    TRY(av_dict_set(&options, "format_whitelist", "matroska,webm,mov,mp4,m4a,3gp,3g2,mj2,ivf", 0));
    TRY(avformat_open_input(&format, path, NULL, &options));
    TRY(avformat_find_stream_info(format, NULL));
    for (unsigned i = 0; i < format->nb_streams; ++i) {
        if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            stream = (int)i;
            break;
        }
    }
    REQUIRE(stream >= 0);
    AVStream *s = format->streams[stream];
    const AVCodecParameters *p = s->codecpar;
    REQUIRE(dimensions(p->width, p->height) && p->color_range != AVCOL_RANGE_JPEG &&
            p->color_trc != AVCOL_TRC_SMPTE2084 && p->color_trc != AVCOL_TRC_ARIB_STD_B67 &&
            s->time_base.num > 0 && s->time_base.den > 0);
    for (int i = 0; i < p->nb_coded_side_data; ++i)
        REQUIRE(!unsupported(p->coded_side_data[i].type));
    int codec = p->codec_id == AV_CODEC_ID_AV1 ? 1 : p->codec_id == AV_CODEC_ID_VP9 ? 9 : 0;
    REQUIRE(codec);
    const AVCodec *impl = avcodec_find_decoder_by_name(codec == 1 ? "libdav1d" : "libvpx-vp9");
    if (!impl) { rc = AVERROR_DECODER_NOT_FOUND; goto done; }
    decoder = avcodec_alloc_context3(impl);
    packet = av_packet_alloc();
    frame = av_frame_alloc();
    if (!decoder || !packet || !frame) { rc = AVERROR(ENOMEM); goto done; }
    TRY(avcodec_parameters_to_context(decoder, p));
    decoder->thread_count = threads;
    decoder->pkt_timebase = s->time_base;
    decoder->max_pixels = 3840 * 2160;
    decoder->err_recognition = AV_EF_EXPLODE;
    TRY(avcodec_open2(decoder, impl, NULL));
    fprintf(stderr, "software decoder=%s threads=%d avcodec=%u\n", impl->name, threads, avcodec_version());
    for (;;) {
        rc = av_read_frame(format, packet);
        int drain = rc == AVERROR_EOF;
        if (!drain && rc < 0) goto done;
        if (!drain && packet->stream_index != stream) {
            av_packet_unref(packet);
            continue;
        }
        REQUIRE(!(packet->flags & AV_PKT_FLAG_CORRUPT));
        TRY(avcodec_send_packet(decoder, drain ? NULL : packet));
        av_packet_unref(packet);
        for (;;) {
            rc = avcodec_receive_frame(decoder, frame);
            if ((!drain && rc == AVERROR(EAGAIN)) || (drain && rc == AVERROR_EOF)) break;
            if (rc < 0) goto done;
            int m = matrix(frame);
            REQUIRE(m && frame->pts != AV_NOPTS_VALUE);
            if (!count) origin = frame->pts;
            REQUIRE(frame->pts >= origin && (origin >= 0 || frame->pts <= INT64_MAX + origin));
            int64_t pts = av_rescale_q(frame->pts - origin, s->time_base, AV_TIME_BASE_Q);
            REQUIRE(pts > last);
            last = pts;
            rc = callback(ctx, frame, codec, frame->width, frame->height, depth(frame),
                          m, pts / (double)AV_TIME_BASE);
            av_frame_unref(frame);
            if (rc) goto done;
            ++count;
        }
        if (drain) break;
    }
    REQUIRE(count && (!s->nb_frames || count == s->nb_frames) &&
            (!format->pb || !format->pb->error));
    rc = 0;
done:
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&decoder);
    avformat_close_input(&format);
    av_dict_free(&options);
    return rc;
#undef TRY
#undef REQUIRE
}
