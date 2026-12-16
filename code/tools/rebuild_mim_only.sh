#!/usr/bin/env bash
# Use only the existing unified toolchains; preserve qualified FFmpeg engines.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(python3 "$ROOT/workspace.py" --path output)"
for path in linux-x64/ffmpeg.real linux-x64/ffprobe windows-x64/ffmpeg.real.exe windows-x64/ffprobe.exe; do
  test -s "$OUT/$path" || { echo "Missing qualified engine: $path" >&2; exit 2; }
done
before="$(cd "$OUT" && sha256sum linux-x64/ffmpeg.real linux-x64/ffprobe windows-x64/ffmpeg.real.exe windows-x64/ffprobe.exe)"
linux_cross=/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-g++
test -x "$linux_cross" || { echo 'Existing unified Linux compiler required' >&2; exit 2; }
"$linux_cross" -std=c++17 -O2 -pipe -pthread -static-libgcc -static-libstdc++ -s "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp" -o "$OUT/linux-x64/ffmpeg_MIM"
cross=/opt/sagetv/targets/win64/ct-ng/bin/x86_64-w64-mingw32-g++
test -x "$cross" || { echo 'Existing unified Windows compiler required' >&2; exit 2; }
"$cross" -std=c++17 -O2 -pipe -pthread -static -static-libgcc -static-libstdc++ -s "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp" -o "$OUT/windows-x64/SageTVTranscoder.exe"
after="$(cd "$OUT" && sha256sum linux-x64/ffmpeg.real linux-x64/ffprobe windows-x64/ffmpeg.real.exe windows-x64/ffprobe.exe)"
test "$before" = "$after" || { echo 'Qualified engine changed' >&2; exit 3; }
"$OUT/linux-x64/ffmpeg_MIM" --mim-version
sha256sum "$OUT/linux-x64/ffmpeg_MIM" "$OUT/windows-x64/SageTVTranscoder.exe"
echo 'PASS both wrappers rebuilt; all four qualified engines unchanged'
