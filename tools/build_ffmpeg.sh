#!/bin/sh
# Build a minimal FFmpeg (H.264 decoder + parser only) for the native and
# WebAssembly targets into third_party/ffmpeg/{native,web}. LGPL-2.1+.
set -e
VER=7.1.1
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR=$ROOT/third_party/ffmpeg
mkdir -p "$DIR"
cd "$DIR"
if [ ! -d ffmpeg-$VER ]; then
  curl -fsSL --retry 2 --retry-all-errors --connect-timeout 20 https://ffmpeg.org/releases/ffmpeg-$VER.tar.xz | tar xJ || {
    echo "ffmpeg.org unavailable, using the GitHub mirror" >&2
    rm -rf ffmpeg-$VER && mkdir ffmpeg-$VER
    curl -fsSL --retry 5 --retry-all-errors https://github.com/FFmpeg/FFmpeg/archive/refs/tags/n$VER.tar.gz |
      tar xz --strip-components=1 -C ffmpeg-$VER
  }
fi
COMMON="--disable-everything --enable-decoder=h264 --enable-parser=h264 --disable-programs --disable-doc
  --disable-avdevice --disable-avformat --disable-avfilter --disable-swresample --disable-swscale
  --disable-network --disable-iconv --disable-zlib --disable-bzlib --disable-lzma --disable-securetransport
  --disable-videotoolbox --disable-audiotoolbox --disable-xlib --disable-sdl2 --disable-pthreads
  --disable-debug --enable-static --disable-shared"
build() {  # $1 = name, rest = extra configure args
  name=$1; shift
  [ -f "$DIR/$name/lib/libavcodec.a" ] && return
  rm -rf "$DIR/build-$name" && mkdir -p "$DIR/build-$name" && cd "$DIR/build-$name"
  # relative: FFmpeg keeps its configure line inside the library
  "$@" ../ffmpeg-$VER/configure --prefix="../$name" $COMMON $EXTRA
  # nor in the file names of its asserts
  echo "CFLAGS+=-ffile-prefix-map=$(cygpath -m "$DIR" 2>/dev/null || echo "$DIR")/=" >> ffbuild/config.mak
  make -j8 >/dev/null && make install >/dev/null
  cd "$DIR"
}
if [ "$TARGETS" = windows ]; then  # llvm-mingw, run from an MSYS2 shell by tools/build_win.sh
  EXTRA="--target-os=mingw32 --arch=x86_64 --cc=clang --cxx=clang++ --ar=llvm-ar --ranlib=llvm-ranlib
    --nm=llvm-nm --disable-x86asm --disable-w32threads" build native env
  echo "ffmpeg ready in $DIR/native"
  exit 0
fi
EXTRA="" build native env
EXTRA="--cc=emcc --cxx=em++ --ar=emar --ranlib=emranlib --nm=emnm --target-os=none --arch=x86_32
  --enable-cross-compile --disable-asm --disable-stripping --extra-cflags=-pthread" build web emconfigure
echo "ffmpeg ready in $DIR/{native,web}"
