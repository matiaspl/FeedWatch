#include <jni.h>
#include <cstdint>
#ifdef FEEDWATCH_NDI_SDK
#include <Processing.NDI.Lib.h>
#include <cstring>
#include <vector>
#endif

extern "C" JNIEXPORT jboolean JNICALL
Java_de_daubli_feedwatch_ndi_HxReceiver_supported(JNIEnv *, jclass) {
#ifdef FEEDWATCH_NDI_SDK
    return JNI_TRUE;
#else
    return JNI_FALSE;
#endif
}

extern "C" JNIEXPORT void JNICALL
Java_de_daubli_feedwatch_ndi_HxReceiver_capture(JNIEnv *env, jclass, jobject sink, jstring name, jstring address, jboolean lowBandwidth) {
#ifdef FEEDWATCH_NDI_SDK
    if (!NDIlib_initialize()) return;
    const char *host = env->GetStringUTFChars(address, nullptr);
    const char *sourceName = env->GetStringUTFChars(name, nullptr);
    if (!host || !sourceName) {
        if (host) env->ReleaseStringUTFChars(address, host);
        if (sourceName) env->ReleaseStringUTFChars(name, sourceName);
        return;
    }
    NDIlib_recv_create_v3_t options{};
    options.color_format = NDIlib_recv_color_format_BGRX_BGRA;
    options.bandwidth = lowBandwidth ? NDIlib_recv_bandwidth_lowest : NDIlib_recv_bandwidth_highest;
    options.allow_video_fields = false;
    auto receiver = NDIlib_recv_create_v3(&options);
    if (!receiver) {
        env->ReleaseStringUTFChars(address, host);
        env->ReleaseStringUTFChars(name, sourceName);
        return;
    }
    NDIlib_source_t source{};
    source.p_ndi_name = sourceName;
    source.p_url_address = host;
    NDIlib_recv_connect(receiver, &source);
    env->ReleaseStringUTFChars(address, host);
    env->ReleaseStringUTFChars(name, sourceName);
    jclass cls = env->GetObjectClass(sink);
    auto control = env->GetMethodID(cls, "control", "()I");
    auto video = env->GetMethodID(cls, "video", "(IIIIIIJJJLjava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)V");
    auto audio = env->GetMethodID(cls, "audio", "(IIIJLjava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)V");
    std::vector<uint8_t> pixels;
    while (!env->ExceptionCheck() && env->CallIntMethod(sink, control) >= 0) {
        NDIlib_video_frame_v2_t v{};
        NDIlib_audio_frame_v2_t a{};
        NDIlib_metadata_frame_t m{};
        auto type = NDIlib_recv_capture_v2(receiver, &v, &a, &m, 100);
        if (type == NDIlib_frame_type_video) {
            if (v.p_data && v.xres > 0 && v.yres > 0 && (int64_t)v.xres * v.yres <= 33554432
                && v.line_stride_in_bytes >= (int64_t)v.xres * 4
                && (v.FourCC == NDIlib_FourCC_video_type_BGRA || v.FourCC == NDIlib_FourCC_video_type_BGRX)) {
                size_t row = size_t(v.xres) * 4;
                pixels.resize(row * v.yres);
                for (int y = 0; y < v.yres; ++y) {
                    auto dst = pixels.data() + y * row;
                    memcpy(dst, v.p_data + size_t(y) * v.line_stride_in_bytes, row);
                    if (v.FourCC == NDIlib_FourCC_video_type_BGRX)
                        for (size_t x = 3; x < row; x += 4) dst[x] = 255;
                }
                auto buf = env->NewDirectByteBuffer(pixels.data(), pixels.size());
                env->CallVoidMethod(sink, video, (jint)0x41524742, v.xres, v.yres,
                    v.frame_rate_N, v.frame_rate_D, 0, (jlong)v.timestamp, (jlong)0,
                    (jlong)v.timecode, buf, nullptr);
                env->DeleteLocalRef(buf);
            }
            NDIlib_recv_free_video_v2(receiver, &v);
        } else if (type == NDIlib_frame_type_audio) {
            if (a.p_data && a.no_samples > 0 && a.no_samples <= 8192 && a.no_channels > 0
                && a.channel_stride_in_bytes >= a.no_samples * 4) {
                auto left = env->NewDirectByteBuffer(a.p_data, a.no_samples * 4);
                jobject right = a.no_channels > 1 ? env->NewDirectByteBuffer(
                    reinterpret_cast<uint8_t *>(a.p_data) + a.channel_stride_in_bytes, a.no_samples * 4) : nullptr;
                env->CallVoidMethod(sink, audio, (jint)0x74776f66, a.sample_rate,
                    a.no_channels > 1 ? 2 : 1, (jlong)a.timecode, left, right);
                env->DeleteLocalRef(left);
                if (right) env->DeleteLocalRef(right);
            }
            NDIlib_recv_free_audio_v2(receiver, &a);
        } else if (type == NDIlib_frame_type_metadata) {
            NDIlib_recv_free_metadata(receiver, &m);
        }
    }
    NDIlib_recv_destroy(receiver);
#endif
}
