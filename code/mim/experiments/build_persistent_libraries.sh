#!/usr/bin/env bash
# Qualification-only pinned libraries; never overwrite qualified runtime outputs.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
source "$ROOT/settings.ini"
test "${SAGETV_FFMPEG_TAG:?}" = "$FFMPEG_TAG"
test "${SAGETV_FFMPEG_COMMIT:?}" = "$FFMPEG_COMMIT"
test "$(cat /opt/sagetv/src/ffmpeg/RELEASE)" = "9.0.1"
DEST="$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-SEEK-002/pinned-libs"
if test -e "$DEST"; then
  test "${1:-}" = --resume || { echo 'Existing build: use explicit --resume after inspection'; exit 2; }
  test ! -L "$DEST" && test -d "$DEST/build" && test -d "$DEST/prefix"
fi
mkdir -p "$DEST/build" "$DEST/prefix"
before="$(sha256sum "$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg.real" "$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffprobe")"
export PKG_CONFIG_PATH=/opt/sagetv/targets/linux64/ffbuild/lib/pkgconfig
cd "$DEST/build"
/opt/sagetv/src/ffmpeg/configure \
  --pkg-config="bash $ROOT/code/mim/experiments/pinned-pkg-config.sh" \
  --cc=/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-gcc \
  --ar=/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-ar \
  --ranlib=/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-ranlib \
  --nm=/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-nm \
  --prefix="$DEST/prefix" --disable-autodetect --disable-programs --disable-doc \
  --disable-debug --disable-network --disable-everything --enable-pic \
  --enable-avcodec --enable-avformat --enable-swscale --enable-swresample --enable-avfilter \
  --enable-filter=buffer,buffersink,bwdif,format,scale,vpp_qsv \
  --enable-protocol=file,pipe --enable-demuxer=mpegts,mov,matroska,mpegps \
  --enable-muxer=mpegts --enable-parser=mpegvideo,h264,aac,ac3 \
  --enable-decoder=mpeg2video,mpeg2_qsv,h264,h264_qsv,ac3,aac,mp2 \
  --enable-encoder=aac,libx264,h264_qsv --enable-gpl --enable-libx264 \
  --enable-libvpl --enable-vaapi --enable-libdrm --pkg-config-flags=--static \
  --extra-cflags=-I/opt/sagetv/targets/linux64/ffbuild/include \
  --extra-ldflags=-L/opt/sagetv/targets/linux64/ffbuild/lib \
  --extra-libs='-lstdc++ -ldl -lpthread'
make -j4
make install
after="$(sha256sum "$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg.real" "$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffprobe")"
test "$before" = "$after"
printf 'pinned_tag=%s\npinned_commit=%s\nqualified_engines_unchanged=true\n' "$FFMPEG_TAG" "$FFMPEG_COMMIT" > "$DEST/BUILD.txt"
echo 'PASS qualification-only pinned libraries built; current engines unchanged'
