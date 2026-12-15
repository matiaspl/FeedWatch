#include <jni.h>
#ifdef FEEDWATCH_LIBVMX
#include <vmxcodec.h>
#endif

extern "C" JNIEXPORT jboolean JNICALL
Java_pl_matiaspl_feedwatchplus_ndi_VmxDecoder_supported(JNIEnv *, jclass) {
#ifdef FEEDWATCH_LIBVMX
    return JNI_TRUE;
#else
    return JNI_FALSE;
#endif
}

extern "C" JNIEXPORT jlong JNICALL
Java_pl_matiaspl_feedwatchplus_ndi_VmxDecoder_open(JNIEnv *, jclass, jint width, jint height, jint colorSpace) {
#ifdef FEEDWATCH_LIBVMX
    if (width <= 0 || height <= 0 || (jlong)width * height > 8847360) return 0;
    auto instance = VMX_Create({width, height}, VMX_PROFILE_DEFAULT, (VMX_COLORSPACE)colorSpace);
    if (instance) VMX_SetThreads(instance, 4);
    return reinterpret_cast<jlong>(instance);
#else
    return 0;
#endif
}

extern "C" JNIEXPORT jboolean JNICALL
Java_pl_matiaspl_feedwatchplus_ndi_VmxDecoder_decode(JNIEnv *env, jclass, jlong handle,
                                                   jobject input, jint length, jobject output, jboolean alpha) {
#ifdef FEEDWATCH_LIBVMX
    auto instance = reinterpret_cast<VMX_INSTANCE *>(handle);
    if (!instance || length < 5 || length > env->GetDirectBufferCapacity(input)) return JNI_FALSE;
    auto data = static_cast<BYTE *>(env->GetDirectBufferAddress(input));
    auto pixels = static_cast<BYTE *>(env->GetDirectBufferAddress(output));
    if (!data || !pixels || env->GetDirectBufferCapacity(output)
            < (jlong)instance->Planes[0].Size.width * instance->Planes[0].Size.height * 4) return JNI_FALSE;
    if (VMX_LoadFrom(instance, data, length) != VMX_ERR_OK) return JNI_FALSE;
    int stride = instance->Planes[0].Size.width * 4;
    return (alpha ? VMX_DecodeBGRA(instance, pixels, stride)
                  : VMX_DecodeBGRX(instance, pixels, stride)) == VMX_ERR_OK;
#else
    return JNI_FALSE;
#endif
}

extern "C" JNIEXPORT void JNICALL
Java_pl_matiaspl_feedwatchplus_ndi_VmxDecoder_close(JNIEnv *, jclass, jlong handle) {
#ifdef FEEDWATCH_LIBVMX
    if (handle) VMX_Destroy(reinterpret_cast<VMX_INSTANCE *>(handle));
#endif
}
