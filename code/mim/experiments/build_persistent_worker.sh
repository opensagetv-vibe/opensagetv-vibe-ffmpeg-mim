#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
TASK="${MIM_EXPERIMENT_TASK:-MIM-SEEK-002}"
case "$TASK" in MIM-SEEK-002|MIM-SEEK-003|MIM-SEEK-004) ;; *) echo 'Unreviewed experiment task'; exit 2;; esac
DEST="$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/$TASK"
LIBRARIES="$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-SEEK-002/pinned-libs"
PREFIX="$LIBRARIES/prefix"
test -s "$LIBRARIES/BUILD.txt"
mkdir -p "$DEST"
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:/opt/sagetv/targets/linux64/ffbuild/lib/pkgconfig"
CC=/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-gcc
case "${1:-}" in
  '') SOURCE=persistent_stream_worker.c; OUTPUT=persistent_stream_worker ;;
  --test-captions) SOURCE=persistent_caption_queue_test.c; OUTPUT=persistent_caption_queue_test ;;
  *) echo 'Unreviewed build mode'; exit 2;;
esac
# External dependency .pc files retain their captured /opt/ffbuild prefix;
# explicit relocated search/include paths precede that harmless stale path.
"$CC" -std=c17 -D_GNU_SOURCE -O2 -Wall -Wextra -Werror \
  -I"$PREFIX/include" -I/opt/sagetv/targets/linux64/ffbuild/include \
  -L"$PREFIX/lib" -L/opt/sagetv/targets/linux64/ffbuild/lib \
  "$ROOT/code/mim/experiments/$SOURCE" \
  $(pkg-config --static --libs libavformat libavfilter libavcodec libswresample libswscale libavutil) \
  -lstdc++ -ldl -lpthread -o "$DEST/$OUTPUT"
sha256sum "$DEST/$OUTPUT"
if test "$OUTPUT" = persistent_caption_queue_test; then "$DEST/$OUTPUT"; echo 'PASS bounded A53 packet/PTS queue tests'; fi
