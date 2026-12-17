// Standalone opt-in path for the kit's limited-range BT.709 AV1 WebM clips.
// Dav1dPicAllocator owns each AVFrame. The renderer retains the individual
// AVBufferRefs via xe_borrow, independently of decoder and frame lifetime.
#include <dav1d/dav1d.h>

static int av1CreatePools(XePool *pool, const Dav1dPictureParameters *p, int format) {
    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || page > INT_MAX || page % DAV1D_PICTURE_ALIGNMENT ||
        256 % DAV1D_PICTURE_ALIGNMENT)
        return DAV1D_ERR(EINVAL);
    // picture.h requires storage for 128-pixel blocks plus extra padding.
    for (int i = 0; i < 3; ++i) {
        int w = FFALIGN(i ? p->w / 2 : p->w, 128);
        int h = FFALIGN(i ? p->h / 2 : p->h, 128);
        pool->pitch[i] = FFALIGN(w * (p->bpc == 10 ? 2 : 1), 256);
        size_t bytes = (size_t)pool->pitch[i] * h + DAV1D_PICTURE_ALIGNMENT;
        pool->planes[i] = av_buffer_pool_init((bytes + page - 1) / page * page, mapPlane);
        if (!pool->planes[i])
            return DAV1D_ERR(ENOMEM);
    }
    pool->width = p->w;
    pool->height = p->h;
    pool->format = format;
    return 0;
}

static int av1Allocate(Dav1dPicture *pic, void *cookie) {
    XePool *pool = cookie;
    const Dav1dPictureParameters *p = &pic->p;
    if (!dimensions(p->w, p->h) || p->layout != DAV1D_PIXEL_LAYOUT_I420 ||
        (p->bpc != 8 && p->bpc != 10))
        return DAV1D_ERR(EINVAL);
    int format = p->bpc == 8 ? AV_PIX_FMT_YUV420P : AV_PIX_FMT_YUV420P10LE;
    if (!pool->planes[0]) {
        int rc = av1CreatePools(pool, p, format);
        if (rc)
            return rc;
    }
    if (pool->width != p->w || pool->height != p->h || pool->format != format)
        return DAV1D_ERR(EINVAL);
    AVFrame *f = av_frame_alloc();
    if (!f)
        return DAV1D_ERR(ENOMEM);
    f->width = p->w;
    f->height = p->h;
    f->format = format;
    int rc = fillPlanes(pool, f);
    if (rc) {
        av_frame_free(&f);
        return rc;
    }
    for (int i = 0; i < 3; ++i)
        pic->data[i] = f->data[i];
    pic->stride[0] = f->linesize[0];
    pic->stride[1] = f->linesize[1];
    pic->allocator_data = f;
    return 0;
}

// May be called on any worker. No writes to the session's shared pool state.
static void av1Release(Dav1dPicture *pic, void *cookie) {
    (void)cookie;
    AVFrame *f = pic->allocator_data;
    av_frame_free(&f);
}

static void av1PacketRelease(const uint8_t *bytes, void *opaque) {
    (void)bytes;
    AVPacket *packet = opaque;
    av_packet_free(&packet);
}

static int av1Compatible(const Dav1dPicture *pic, const AVCodecParameters *par) {
    const Dav1dSequenceHeader *seq = pic->seq_hdr;
    const AVFrame *f = pic->allocator_data;
    if (!seq || !f || seq->color_range || seq->profile != 0 || seq->mtrx != DAV1D_MC_BT709 ||
        (seq->trc != DAV1D_TRC_BT709 && seq->trc != DAV1D_TRC_UNKNOWN) ||
        (seq->pri != DAV1D_COLOR_PRI_BT709 && seq->pri != DAV1D_COLOR_PRI_UNKNOWN) ||
        pic->mastering_display || pic->content_light || pic->itut_t35 || f->width != par->width ||
        f->height != par->height || f->width != pic->p.w || f->height != pic->p.h ||
        depth(f) != pic->p.bpc)
        return 0;
    for (int i = 0; i < 3; ++i)
        if (pic->data[i] != f->data[i] || pic->stride[i != 0] != f->linesize[i])
            return 0;
    return 1;
}

int xe_decode_av1_borrowed(const char *path, int threads, int nativeVP9, double seekSeconds,
                           void *ctx, XeFrame callback) {
    if (!callback || threads < 1 || threads > 32 || nativeVP9 || seekSeconds != 0)
        return AVERROR(EINVAL);
    XePool pool = {0};
    Dav1dSettings settings;
    dav1d_default_settings(&settings);
    settings.n_threads = threads;
    settings.apply_grain = 1;
    settings.frame_size_limit = 3840 * 2160;
    settings.allocator = (Dav1dPicAllocator){&pool, av1Allocate, av1Release};

    AVFormatContext *format = NULL;
    AVPacket *packet = NULL;
    Dav1dContext *d = NULL;
    Dav1dData data = {0};
    Dav1dPicture pic = {0};
    int rc = AVERROR_INVALIDDATA, eof = 0;
    int64_t origin = 0, last = -1, frames = 0, packets = 0;
    int index = openVideo(path, &format);
    if (index < 0 || !strstr(format->iformat->name, "webm"))
        goto done;
    AVStream *s = format->streams[index];
    AVCodecParameters *p = s->codecpar;
    if (p->codec_id != AV_CODEC_ID_AV1 || !dimensions(p->width, p->height) ||
        s->time_base.num <= 0 || s->time_base.den <= 0 || p->color_range != AVCOL_RANGE_MPEG ||
        p->color_space != AVCOL_SPC_BT709 ||
        (p->color_trc != AVCOL_TRC_BT709 && p->color_trc != AVCOL_TRC_UNSPECIFIED) ||
        (p->color_primaries != AVCOL_PRI_BT709 && p->color_primaries != AVCOL_PRI_UNSPECIFIED))
        goto done;
    for (int i = 0; i < p->nb_coded_side_data; ++i)
        if (unsupported(p->coded_side_data[i].type))
            goto done;
    if (dav1d_open(&d, &settings))
        goto done;
    fprintf(stderr, "software decoder=dav1d-planes threads=%d dav1d=%s\n", threads,
            dav1d_version());
    for (;;) {
        if (!eof && !data.sz) {
            packet = av_packet_alloc();
            if (!packet)
                goto done;
            int status = av_read_frame(format, packet);
            if (status == AVERROR_EOF)
                eof = 1;
            else if (status < 0)
                goto done;
            else if (packet->stream_index != index) {
                av_packet_free(&packet);
                continue;
            } else {
                if (packet->size <= 0 ||
                    (packet->flags & (AV_PKT_FLAG_CORRUPT | AV_PKT_FLAG_DISCARD)) ||
                    packet->pts == AV_NOPTS_VALUE ||
                    av_packet_get_side_data(packet, AV_PKT_DATA_ENCRYPTION_INFO, NULL) ||
                    dav1d_data_wrap(&data, packet->data, packet->size, av1PacketRelease, packet))
                    goto done;
                data.m.timestamp = packet->pts;
                packet = NULL;
                ++packets;
            }
        }
        int sent = eof ? 0 : dav1d_send_data(d, &data);
        if (sent && sent != DAV1D_ERR(EAGAIN))
            goto done;
        int result = dav1d_get_picture(d, &pic);
        if (result == DAV1D_ERR(EAGAIN)) {
            if (eof)
                break;
            if (sent == DAV1D_ERR(EAGAIN))
                goto done;
            continue;
        }
        if (result || !av1Compatible(&pic, p) || pic.m.timestamp == AV_NOPTS_VALUE)
            goto done;
        if (!frames)
            origin = pic.m.timestamp;
        if (pic.m.timestamp < origin || (origin < 0 && pic.m.timestamp > INT64_MAX + origin))
            goto done;
        int64_t pts = av_rescale_q(pic.m.timestamp - origin, s->time_base, AV_TIME_BASE_Q);
        if (pts <= last)
            goto done;
        last = pts;
        int stop = callback(ctx, pic.allocator_data, 1, pic.p.w, pic.p.h, pic.p.bpc, 709,
                            pts / (double)AV_TIME_BASE);
        dav1d_picture_unref(&pic);
        if (stop) {
            rc = stop;
            goto done;
        }
        ++frames;
    }
    // The kit produces a single visible frame per packet. Don't accept a
    // missing delayed picture as clean EOF.
    if (frames && frames == packets && (!s->nb_frames || s->nb_frames == frames) &&
        (!format->pb || !format->pb->error))
        rc = 0;
done:
    dav1d_picture_unref(&pic);
    dav1d_data_unref(&data);
    av_packet_free(&packet);
    if (d)
        dav1d_close(&d);
    for (int i = 0; i < 3; ++i)
        av_buffer_pool_uninit(&pool.planes[i]);
    avformat_close_input(&format);
    return rc;
}
