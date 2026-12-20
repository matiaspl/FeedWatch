// Modified for FeedWatch by the matiaspl fork (application and package identity).
#include <jni.h>
#include <android/log.h>
#include <poll.h>
#include <sys/socket.h>
#include <cstring>
#include <string>
#include <cerrno>
#include <unistd.h>
extern "C" {
#include <noidea/recv.h>
void feedwatch_set_network(uint64_t handle);
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}

namespace {
// All libnoidea calls and callbacks run on the Java capture thread.
struct Capture {
    JNIEnv *env;
    jobject sink;
    jmethodID video, audio, tally, routing;

    jobject bytes(uint8_t *p, size_t n) {
        return p && n ? env->NewDirectByteBuffer(p, n) : nullptr;
    }
};

int deliver(noidea_packet_t *packet, void *opaque) {
    auto &c = *static_cast<Capture *>(opaque);
    auto env = c.env;
    if (env->PushLocalFrame(8) < 0) return -1;
    if (packet->type == NDI_DATA_VIDEO) {
        auto &v = *static_cast<noidea_packet_video_t *>(packet->packet);
        if (v.data && v.size)
            env->CallVoidMethod(c.sink, c.video, v.fourcc, v.width, v.height, v.fps_num, v.fps_den,
                (jint)(v.field << 8), (jlong)0, (jlong)0, (jlong)v.timecode, c.bytes(v.data, v.size), nullptr);
    } else if (packet->type == NDI_DATA_AUDIO) {
        auto &a = *static_cast<noidea_packet_audio_t *>(packet->packet);
        if (a.fourcc == NDI_FOURCC_FOWT || a.fourcc == NDI_FOURCC_SOWT) {
            size_t length = size_t(a.num_samples) * (a.fourcc == NDI_FOURCC_FOWT ? 4 : 2);
            if (a.data[0])
                env->CallVoidMethod(c.sink, c.audio, a.fourcc, a.sample_rate, a.num_channels,
                    (jlong)a.timecode, c.bytes(a.data[0], length),
                    a.num_channels > 1 ? c.bytes(a.data[1], length) : nullptr);
        }
    } else if (packet->type == NDI_DATA_METADATA) {
        auto &m = *static_cast<noidea_packet_metadata_t *>(packet->packet);
        std::string xml(m.data, m.size);
        if (xml.compare(0, 12, "<ndi_routing") == 0)
            env->CallVoidMethod(c.sink, c.routing, c.bytes(reinterpret_cast<uint8_t *>(m.data), m.size));
        else if (xml.find("<ndi_tally_echo") != std::string::npos)
            env->CallVoidMethod(c.sink, c.tally, xml.find("on_program=\"true\"") != std::string::npos,
                xml.find("on_preview=\"true\"") != std::string::npos);
    }
    env->PopLocalFrame(nullptr);
    bool failed = env->ExceptionCheck();
    // The library checks errno after callbacks even in blocking mode.
    errno = 0;
    return failed ? -1 : 0;
}

struct SpeedHQ {
    AVCodecContext *codec = nullptr;
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    SwsContext *scale = nullptr;
    unsigned failures = 0;
    bool reportedFormat = false;
    ~SpeedHQ() {
        avcodec_free_context(&codec);
        av_frame_free(&frame);
        av_packet_free(&packet);
        sws_freeContext(scale);
    }
};
}

extern "C" JNIEXPORT void JNICALL
Java_de_daubli_feedwatch_ndi_NdiReceiver_capture(JNIEnv *env, jobject self, jstring address, jint port, jboolean lowBandwidth, jlong networkHandle) {
    jclass cls = env->GetObjectClass(self);
    Capture c{env, self,
        env->GetMethodID(cls,"video","(IIIIIIJJJLjava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)V"),
        env->GetMethodID(cls,"audio","(IIIJLjava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)V"),
        env->GetMethodID(cls,"tally","(ZZ)V"),
        env->GetMethodID(cls,"routing","(Ljava/nio/ByteBuffer;)V")};
    auto control = env->GetMethodID(cls,"control","()I");
    if (env->ExceptionCheck()) return;
    auto host = env->GetStringUTFChars(address, nullptr);
    if (!host) return;
    noidea_opts opts{host, (uint16_t)port, NDI_TALLY_NONE};
    auto ctx = noidea_recv_create(&opts, deliver, &c, 0);
    const char *stage = "connect";
    feedwatch_set_network((uint64_t)networkHandle);
    int connected = ctx && (!lowBandwidth || noidea_recv_set_low_bandwidth(ctx) == 0)
            ? noidea_recv_connect(ctx) : -1;
    feedwatch_set_network(0);
    if (connected == 0) {
        stage = "handshake";
        pollfd fd{noidea_recv_get_socket_fd(ctx), POLLIN, 0};
        timeval timeout{2, 0};
        setsockopt(fd.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(fd.fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        if (noidea_recv_send_metadata(ctx) == 0) {
            int partial = 0;
            while (!env->ExceptionCheck()) {
                int action = env->CallIntMethod(self, control);
                if (action < 0 || env->ExceptionCheck()) {
                    stage = nullptr;
                    break;
                }
                stage = "poll";
                int ready = poll(&fd, 1, 100);
                if (!ready || (ready < 0 && errno == EINTR)) continue;
                if (ready < 0 || !(fd.revents & POLLIN)) break;
                // libnoidea expects a complete common header even on fragmented TCP reads.
                uint8_t header[12];
                stage = "packet header";
                ssize_t n = recv(fd.fd, header, sizeof header, MSG_PEEK);
                if (n < 0 && errno == EINTR) continue;
                if (n == 0) {
                    stage = "peer closed";
                    errno = 0;
                    break;
                }
                if (n < 0) break;
                if (n < sizeof header) {
                    if (fd.revents & POLLHUP || ++partial >= 2000) break;
                    usleep(1000);
                    continue;
                }
                partial = 0;
                uint16_t type;
                uint32_t sub, body;
                memcpy(&type, header + 2, 2);
                memcpy(&sub, header + 4, 4);
                memcpy(&body, header + 8, 4);
                // Reject impossible sizes before the library allocates packet storage.
                if (type > 2 || sub > 65536 || body > 32 * 1024 * 1024 ||
                    sub < (type == 0 ? 56u : type == 1 ? 24u : 8u)) break;
                stage = "packet payload";
                errno = 0;
                int captured = noidea_recv_capture(ctx);
                if (captured < 0) {
                    __android_log_print(ANDROID_LOG_WARN, "FeedWatch",
                        "Packet failed: type=%u header=%u body=%u result=%d errno=%d",
                        type, sub, body, captured, errno);
                    break;
                }
            }
        }
    }
    if (stage) __android_log_print(ANDROID_LOG_WARN, "FeedWatch",
        "Receiver disconnected during %s (errno %d)", stage, errno);
    if (ctx) noidea_recv_close(ctx);
    env->ReleaseStringUTFChars(address, host);
}

extern "C" JNIEXPORT jlong JNICALL
Java_de_daubli_feedwatch_ndi_SpeedHQ_open(JNIEnv *, jclass, jint tag, jint w, jint h) {
    auto s = new SpeedHQ;
    auto decoder = avcodec_find_decoder(AV_CODEC_ID_SPEEDHQ);
    s->codec = avcodec_alloc_context3(decoder);
    if (s->codec && decoder && s->frame && s->packet) {
        s->codec->codec_tag = tag;
        s->codec->width = w;
        s->codec->height = h;
        s->codec->thread_type = FF_THREAD_SLICE;
        s->codec->thread_count = 4;
        if (tag == NDI_FOURCC_SPEEDHQ || tag == MKTAG('S', 'H', 'Q', '0') || tag == MKTAG('S', 'H', 'Q', '7')) {
            if (av_opt_set_int(s->codec->priv_data, "high_precision", 1, 0) < 0) {
                delete s;
                return 0;
            }
        }
        if (avcodec_open2(s->codec, decoder, nullptr) == 0) return (jlong)s;
    }
    delete s;
    return 0;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_de_daubli_feedwatch_ndi_SpeedHQ_decode(JNIEnv *env, jclass, jlong handle, jobject input, jint size, jint field, jobject output) {
    auto &s = *reinterpret_cast<SpeedHQ *>(handle);
    av_packet_unref(s.packet);
    if (size <= 0 || size > env->GetDirectBufferCapacity(input)) return false;
    const auto *encoded = static_cast<const uint8_t *>(env->GetDirectBufferAddress(input));
    if (!encoded) return false;
    if (!s.reportedFormat) {
        __android_log_print(ANDROID_LOG_DEBUG, "FeedWatch",
            "SpeedHQ input: %s packets, tag %08x", encoded[0] & 0x80 ? "row" : "classic", s.codec->codec_tag);
        s.reportedFormat = true;
    }
    if (av_new_packet(s.packet, size) < 0) return false;
    memcpy(s.packet->data, encoded, size);
    if (size >= 4) {
        uint8_t *header = s.packet->data;
        int secondField = header[1] | (header[2] << 8) | (header[3] << 16);
        // Some NDI senders point one past a single field. FFmpeg uses an overlapping field.
        if (secondField == size) {
            header[1] = 4;
            header[2] = header[3] = 0;
        }
    }
    int result = avcodec_send_packet(s.codec, s.packet);
    if (result >= 0) result = avcodec_receive_frame(s.codec, s.frame);
    if (result < 0) {
        if (s.failures++ % 120 == 0) {
            char error[AV_ERROR_MAX_STRING_SIZE];
            av_strerror(result, error, sizeof(error));
            __android_log_print(ANDROID_LOG_WARN, "FeedWatch",
                "SpeedHQ %dx%d decode failed: %s (%d bytes, header %02x)",
                s.codec->width, s.codec->height, error, size, s.packet->data[0]);
        }
        return false;
    }
    s.failures = 0;
    auto f = s.frame;
    const AVPixFmtDescriptor *descriptor = av_pix_fmt_desc_get((AVPixelFormat)f->format);
    const bool alpha = descriptor && (descriptor->flags & AV_PIX_FMT_FLAG_ALPHA);
    const int row = (alpha ? 4 : 2) * f->width;
    const int outputHeight = field == 0 ? f->height : 2 * f->height;
    if (1LL * row * outputHeight > env->GetDirectBufferCapacity(output)) return false;
    s.scale = sws_getCachedContext(s.scale, f->width, f->height, (AVPixelFormat)f->format,
        f->width, f->height, alpha ? AV_PIX_FMT_BGRA : AV_PIX_FMT_UYVY422,
        SWS_BILINEAR, nullptr, nullptr, nullptr);
    auto pixels = static_cast<uint8_t *>(env->GetDirectBufferAddress(output));
    if (!pixels) return false;
    const int parity = field == 2 ? 1 : 0;
    uint8_t *dst[] = {pixels + parity * row, nullptr, nullptr, nullptr};
    int stride[] = {field == 0 ? row : 2 * row, 0, 0, 0};
    if (!s.scale || sws_scale(s.scale, f->data, f->linesize, 0, f->height, dst, stride) != f->height)
        return false;
    if (field != 0) {
        // Bob: present each field at full height, filling lines of the opposite parity.
        for (int y = 0; y < outputHeight; y += 2)
            memcpy(pixels + (y + 1 - parity) * row, pixels + (y + parity) * row, row);
    }
    return true;
}

extern "C" JNIEXPORT void JNICALL
Java_de_daubli_feedwatch_ndi_SpeedHQ_close(JNIEnv *, jclass, jlong handle) {
    delete reinterpret_cast<SpeedHQ *>(handle);
}
