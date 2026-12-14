cmake_minimum_required(VERSION 3.22)
project(FeedWatch)
set(LIBNOIDEA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../libnoidea" CACHE PATH "libnoidea HX checkout")
# FFmpeg decodes classic SpeedHQ. The pinned libnoidea advertises newer
# coding tools unconditionally, which makes real senders emit incompatible
# row-coded frames. Keep the sibling checkout untouched.
set(receiver "${LIBNOIDEA_DIR}/src/recv.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${receiver}")
file(READ "${receiver}" receiver_source)
foreach(feature shq_skip_block shq_short_dc)
    set(enabled [=[=\"true\"]=])
    set(disabled [=[=\"false\"]=])
    string(REPLACE "${feature}${enabled}" "${feature}${disabled}" receiver_source "${receiver_source}")
    string(FIND "${receiver_source}" "${feature}${disabled}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Unknown libnoidea handshake for ${feature}. Check the pinned version in README.md.")
    endif()
endforeach()
set(android_receiver "${CMAKE_CURRENT_BINARY_DIR}/recv-android.c")
file(CONFIGURE OUTPUT "${android_receiver}" CONTENT "${receiver_source}" @ONLY)
add_library(noidea SHARED "${android_receiver}" "${LIBNOIDEA_DIR}/src/scramble.c")
set_source_files_properties("${android_receiver}" PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/socket-compat.h")
target_include_directories(noidea PUBLIC "${LIBNOIDEA_DIR}/include" PRIVATE "${LIBNOIDEA_DIR}/src")
target_compile_definitions(noidea PRIVATE HAVE_POLL=1)

set(root "${CMAKE_CURRENT_SOURCE_DIR}/../../../build/speedhq")
set(ff "${root}/${ANDROID_ABI}")
set(libs "${ff}/lib/libavcodec.a" "${ff}/lib/libswscale.a" "${ff}/lib/libavutil.a")
add_custom_command(OUTPUT ${libs}
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/build-speedhq.sh" "${ANDROID_ABI}" "${ANDROID_NDK}" "${root}"
    DEPENDS build-speedhq.sh VERBATIM)
add_custom_target(speedhq DEPENDS ${libs})
find_package(oboe REQUIRED CONFIG)
add_library(ndi-wrapper SHARED receive.cpp ndi-audio-player.cpp)
add_dependencies(ndi-wrapper speedhq)
target_include_directories(ndi-wrapper PRIVATE "${ff}/include")
target_link_libraries(ndi-wrapper noidea oboe::oboe ${libs} log m)

# NDK r27's flexible-page setting only covers 64-bit targets.
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_link_options(noidea PRIVATE -Wl,-z,max-page-size=16384)
    target_link_options(ndi-wrapper PRIVATE -Wl,-z,max-page-size=16384)
endif()
