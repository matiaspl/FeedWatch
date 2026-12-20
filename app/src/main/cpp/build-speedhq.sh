#!/bin/sh
set -eu
abi=$1
ndk=$2
root=$3
patch_dir=$(CDPATH= cd -- "$(dirname -- "$0")/ffmpeg-patches" && pwd)
version=9.1
mkdir -p "$root"
cd "$root"
archive=ffmpeg-$version.tar.xz
if [ ! -f "$archive" ]; then
    curl -fsSL --retry 3 "https://ffmpeg.org/releases/$archive" -o "$archive.$$"
    mv "$archive.$$" "$archive"
fi
echo "1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433  $archive" | shasum -a 256 -c -
asm=
case $abi in
    arm64-v8a) arch=aarch64; target=aarch64-linux-android ;;
    armeabi-v7a) arch=arm; target=armv7a-linux-androideabi ;;
    x86) asm=--disable-asm; arch=x86; target=i686-linux-android ;;
    x86_64) asm=--disable-asm; arch=x86_64; target=x86_64-linux-android ;;
    *) exit 1 ;;
esac
case $(uname) in
    Darwin) host=darwin-x86_64 ;;
    Linux) host=linux-x86_64 ;;
    *) echo "Use Linux or macOS for the Android FFmpeg build" >&2; exit 1 ;;
esac
export PATH="$ndk/toolchains/llvm/prebuilt/$host/bin:$PATH"
mkdir -p "$abi/src"
tar -xf "$archive" -C "$abi/src" --strip-components=1
cd "$abi/src"
for patch_file in "$patch_dir"/000*.patch; do
    patch -p1 -f < "$patch_file"
done
./configure --prefix="$root/$abi" --target-os=android --arch="$arch" --enable-cross-compile \
    --cc="${target}25-clang" --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib --strip=llvm-strip \
    --enable-pic --disable-autodetect --disable-everything --disable-programs --disable-doc \
    --disable-avdevice --disable-avformat --disable-avfilter --disable-swresample --disable-network \
    $asm --disable-debug --disable-x86asm --enable-decoder=speedhq --enable-swscale
make -j4 install-libs install-headers
