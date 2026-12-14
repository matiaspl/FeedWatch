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
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

namespace {
// All libnoidea calls and callbacks run on the Java capture thread.
struct Capture {
    JNIEnv *env;
    jobject sink;
    jmethodID video, audio, tally;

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
                v.flags, (jlong)v.pts, (jlong)v.dts, (jlong)v.timecode,
                c.bytes(v.data, v.size), c.bytes(v.extra_data, v.extra_size));
    } else if (packet->type == NDI_DATA_AUDIO) {
        auto &a = *static_cast<noidea_packet_audio_t *>(packet->packet);
        bool pcm = a.fourcc == NDI_FOURCC_FOWT || a.fourcc == NDI_FOURCC_SOWT;
        size_t length = size_t(a.num_samples) * (a.fourcc == NDI_FOURCC_FOWT ? 4 : 2);
        jobject data = pcm ? c.bytes(a.data[0], length) : c.bytes(a.compressed_data, a.compressed_size);
        jobject extra = pcm ? c.bytes(a.data[1], length) : c.bytes(a.extra_data, a.extra_size);
        if (data)
            env->CallVoidMethod(c.sink, c.audio, a.fourcc, a.sample_rate, a.num_channels,
                (jlong)(a.pts ? a.pts : a.timecode), data, extra);
    } else if (packet->type == NDI_DATA_METADATA) {
        auto &m = *static_cast<noidea_packet_metadata_t *>(packet->packet);
        std::string xml(m.data, m.size);
        if (xml.find("<ndi_tally_echo") != std::string::npos)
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
    ~SpeedHQ() {
        avcodec_free_context(&codec);
        av_frame_free(&frame);
        av_packet_free(&packet);
        sws_freeContext(scale);
    }
};
}

extern "C" JNIEXPORT void JNICALL
Java_de_daubli_feedwatch_ndi_NdiReceiver_capture(JNIEnv *env, jobject self, jstring address, jint port) {
    jclass cls = env->GetObjectClass(self);
    Capture c{env, self,
        env->GetMethodID(cls,"video","(IIIIIIJJJLjava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)V"),
        env->GetMethodID(cls,"audio","(IIIJLjava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)V"),
        env->GetMethodID(cls,"tally","(ZZ)V")};
    auto control = env->GetMethodID(cls,"control","()I");
    if (env->ExceptionCheck()) return;
    auto host = env->GetStringUTFChars(address, nullptr);
    if (!host) return;
    noidea_opts opts{host, (uint16_t)port, NDI_TALLY_NONE};
    auto ctx = noidea_recv_create(&opts, deliver, &c, 0);
    const char *stage = "connect";
    if (ctx && noidea_recv_connect(ctx) == 0) {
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
                stage = "keyframe request";
                if (action && noidea_recv_request_keyframe(ctx) < 0) break;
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
                if (noidea_recv_capture(ctx) < 0) break;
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
        if (avcodec_open2(s->codec, decoder, nullptr) == 0) return (jlong)s;
    }
    delete s;
    return 0;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_de_daubli_feedwatch_ndi_SpeedHQ_decode(JNIEnv *env, jclass, jlong handle, jobject input, jint size, jobject output) {
    auto &s = *reinterpret_cast<SpeedHQ *>(handle);
    av_packet_unref(s.packet);
    if (size <= 0 || size > env->GetDirectBufferCapacity(input) || av_new_packet(s.packet, size) < 0) return false;
    memcpy(s.packet->data, env->GetDirectBufferAddress(input), size);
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
    if (2LL * f->width * f->height > env->GetDirectBufferCapacity(output)) return false;
    s.scale = sws_getCachedContext(s.scale, f->width, f->height, (AVPixelFormat)f->format,
        f->width, f->height, AV_PIX_FMT_UYVY422, SWS_BILINEAR, nullptr, nullptr, nullptr);
    uint8_t *dst[] = {static_cast<uint8_t *>(env->GetDirectBufferAddress(output)), nullptr, nullptr, nullptr};
    int stride[] = {2 * f->width, 0, 0, 0};
    return s.scale && sws_scale(s.scale, f->data, f->linesize, 0, f->height, dst, stride) == f->height;
}

extern "C" JNIEXPORT void JNICALL
Java_de_daubli_feedwatch_ndi_SpeedHQ_close(JNIEnv *, jclass, jlong handle) {
    delete reinterpret_cast<SpeedHQ *>(handle);
}
