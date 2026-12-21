cmake_minimum_required(VERSION 3.22)
project(FeedWatch)
set(LIBNOIDEA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/libnoidea" CACHE PATH "Vendored libnoidea")
# The patched FFmpeg 9.1 decoder supports SpeedHQ row packets, including
# skipped macroblocks and DC-only blocks advertised by libnoidea.
set(receiver "${LIBNOIDEA_DIR}/src/recv.c")
add_library(noidea SHARED "${receiver}" "${LIBNOIDEA_DIR}/src/scramble.c")
target_link_libraries(noidea log android)
set_source_files_properties("${receiver}" PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/socket-compat.h")
target_include_directories(noidea PUBLIC "${LIBNOIDEA_DIR}/include" PRIVATE "${LIBNOIDEA_DIR}/src")
target_compile_definitions(noidea PRIVATE HAVE_POLL=1)

set(root "${CMAKE_CURRENT_SOURCE_DIR}/../../../build/speedhq/9.1")
file(GLOB speedhq_patches CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg-patches/*.patch")
set(ff "${root}/${ANDROID_ABI}")
set(libs "${ff}/lib/libavcodec.a" "${ff}/lib/libswscale.a" "${ff}/lib/libavutil.a")
add_custom_command(OUTPUT ${libs}
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/build-speedhq.sh" "${ANDROID_ABI}" "${ANDROID_NDK}" "${root}"
    DEPENDS build-speedhq.sh ${speedhq_patches} VERBATIM)
add_custom_target(speedhq DEPENDS ${libs})
find_package(oboe REQUIRED CONFIG)
add_library(ndi-wrapper SHARED receive.cpp ndi-audio-player.cpp vmx-decoder.cpp hx-receiver.cpp)
# The optional NDI SDK is supplied locally by the developer.
if(NDI_SDK_DIR)
    if(NOT EXISTS "${NDI_SDK_DIR}/include/Processing.NDI.Lib.h" OR
       NOT EXISTS "${NDI_SDK_DIR}/lib/${ANDROID_ABI}/libndi.so")
        message(FATAL_ERROR "NDI_SDK_DIR must contain include and lib/<abi>/libndi.so")
    endif()
    add_library(ndi_sdk SHARED IMPORTED)
    set_target_properties(ndi_sdk PROPERTIES IMPORTED_LOCATION "${NDI_SDK_DIR}/lib/${ANDROID_ABI}/libndi.so")
    target_include_directories(ndi-wrapper PRIVATE "${NDI_SDK_DIR}/include")
    target_compile_definitions(ndi-wrapper PRIVATE FEEDWATCH_NDI_SDK=1)
    target_link_libraries(ndi-wrapper ndi_sdk)
endif()
# Upstream libvmx's NEON decoder is supported on Android ARM64.
if(ANDROID_ABI STREQUAL "arm64-v8a")
    set(LIBVMX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/libvmx" CACHE PATH "Vendored libvmx")
    if(NOT EXISTS "${LIBVMX_DIR}/src/vmxcodec.cpp")
        message(FATAL_ERROR "libvmx checkout missing. See the build instructions in README.md.")
    endif()
    add_library(vmx SHARED "${LIBVMX_DIR}/src/vmxcodec.cpp" "${LIBVMX_DIR}/src/vmxcodec_arm.cpp")
    target_include_directories(vmx PUBLIC "${LIBVMX_DIR}/src")
    target_compile_options(vmx PRIVATE -O3 -fdeclspec)
    target_link_options(vmx PRIVATE "-Wl,-z,max-page-size=16384")
    target_link_libraries(ndi-wrapper vmx)
    target_compile_definitions(ndi-wrapper PRIVATE FEEDWATCH_LIBVMX=1)
endif()
add_dependencies(ndi-wrapper speedhq)
target_include_directories(ndi-wrapper PRIVATE "${ff}/include")
target_link_libraries(ndi-wrapper noidea oboe::oboe ${libs} log m)

# NDK r27's flexible-page setting only covers 64-bit targets.
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_link_options(noidea PRIVATE -Wl,-z,max-page-size=16384)
    target_link_options(ndi-wrapper PRIVATE -Wl,-z,max-page-size=16384)
endif()
