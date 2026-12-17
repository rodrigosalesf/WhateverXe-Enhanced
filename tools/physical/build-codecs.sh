#!/bin/bash
set -euo pipefail
root=$PWD
export MACOSX_DEPLOYMENT_TARGET=13.0
mkdir -p build/codecs Kit/XePlayer.app/Contents/Frameworks Kit/Sources
cp tools/physical/{decode.c,dav1d_planes.inc,wxf.c,build-codecs.sh} Kit/Sources/
cd build/codecs
prefix=$PWD/local
export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig"
source_tree() {
  curl -fsSL --retry 3 "https://codeload.github.com/$1/tar.gz/$2" -o "$root/Kit/Sources/$3-$2.tar.gz"
  mkdir "$3"
  tar xf "$root/Kit/Sources/$3-$2.tar.gz" --strip-components=1 -C "$3"
}
source_tree videolan/dav1d 42b2b24fb8819f1ed3643aa9cf2a62f03868e3aa dav1d
source_tree webmproject/libvpx d168454ecd099805c675d4a98c66f4891373302a vpx
source_tree FFmpeg/FFmpeg 3a0867c2bfda4a4d4309ca1a8cbdc6175e67f587 ffmpeg
cp dav1d/COPYING "$root/Kit/Sources/dav1d-license"
cp vpx/{LICENSE,PATENTS} ffmpeg/COPYING.LGPLv2.1 "$root/Kit/Sources/"
meson setup dav-build dav1d --prefix="$prefix" --libdir=lib --buildtype=release --default-library=static -Denable_tools=false -Denable_tests=false
ninja -C dav-build install
(cd vpx && ./configure --prefix="$prefix" --target=x86_64-darwin20-gcc --as=nasm --enable-pic --disable-examples --disable-unit-tests --disable-tools --disable-docs --disable-vp8 --disable-vp9-encoder --enable-vp9-highbitdepth && make -j4 && make install)
(cd ffmpeg && ./configure --prefix="$prefix" --disable-autodetect --disable-network --disable-doc --disable-programs --disable-everything --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --enable-pic --enable-libdav1d --enable-libvpx --enable-decoder=libdav1d,libvpx_vp9,vp9 --enable-parser=av1,vp9 --enable-demuxer=matroska,mov,ivf --enable-protocol=file --extra-cflags="-I$prefix/include" --extra-ldflags="-L$prefix/lib" && make -j4 && make install)
cd "$root"
clang -std=c11 -O3 -Wall -Wextra -DXE_DAV1D -dynamiclib tools/physical/decode.c \
  $(pkg-config --static --cflags --libs libavformat libavcodec libavutil dav1d) \
  -install_name @rpath/libXeDecode.dylib -o Kit/XePlayer.app/Contents/Frameworks/libXeDecode.dylib
clang -O3 -std=c11 -Wall -Wextra -Werror tools/physical/wxf.c \
  -LKit/XePlayer.app/Contents/Frameworks -lXeDecode \
  -Wl,-rpath,@executable_path/XePlayer.app/Contents/Frameworks -o Kit/wxf
