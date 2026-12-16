#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
MIM_VERSION="$(sed -n 's/^VERSION=//p' "$ROOT/release.properties" | tr -d '\r')"
[[ "$MIM_VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
OUT="$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64"

mkdir -p "$OUT"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
MIM="$TMP/ffmpeg"
CXX_BIN="${CXX:-g++}"
python3 -m unittest discover -s "$ROOT/code/mim/tests" -p test_motion_edge_quality.py
python3 -m unittest discover -s "$ROOT/code/mim/tests" -p test_native_filter_patches.py
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror "$ROOT/code/mim/tests/amf_rate_properties_test.c" -o "$TMP/amf-rate-properties-test"
"$TMP/amf-rate-properties-test"
"$CXX_BIN" -std=c++17 -O2 "$ROOT/code/mim/tests/active_ts_seek_test.cpp" -o "$TMP/active-ts-seek-test"
"$TMP/active-ts-seek-test"
bash "$ROOT/code/mim/tests/run_preflight_cache_test.sh"
"$CXX_BIN" -std=c++17 -O2 -pipe -pthread -static -s \
  "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp" -o "$MIM"
"$CXX_BIN" -std=c++17 -O1 -pthread "$ROOT/code/mim/tests/push_rate_bridge_test.cpp" -o "$TMP/push-rate-bridge-test"
"$TMP/push-rate-bridge-test" "$TMP/push-rate-bridge"
"$CXX_BIN" -std=c++17 -O1 -pthread "$ROOT/code/mim/tests/push_audio_selection_test.cpp" -o "$TMP/push-audio-test"
"$TMP/push-audio-test" "$TMP/push-audio"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_mpegts_probe_tests.py"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_active_ts_seek_tests.py"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_vaapi_caption_repack_tests.py"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_hardware_backend_tests.py"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_software_deinterlace_tests.py"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_qsv_budget_tests.py"
MIM_PROBE_TEST_BINARY="$MIM" python3 "$ROOT/code/mim/tests/run_push_fast_stop_tests.py"
"$CXX_BIN" -std=c++17 -pthread "$ROOT/code/mim/tests/windows_qsv_device_test.cpp" -o "$TMP/windows-qsv-device-test"
"$TMP/windows-qsv-device-test"
"$CXX_BIN" -std=c++17 -pthread "$ROOT/code/mim/tests/windows_status_identity_test.cpp" -o "$TMP/windows-status-identity-test"
"$TMP/windows-status-identity-test"
"$CXX_BIN" -std=c++17 -O1 -pthread "$ROOT/code/mim/tests/windows_amf_filter_test.cpp" -o "$TMP/windows-amf-filter-test"
"$TMP/windows-amf-filter-test" "$TMP/windows-amf-filter"
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then
  if [[ "${MIM_TEST_SOFTWARE_ONLY:-0}" == 1 ]]; then
    echo ' V..... libx264'
    exit 0
  fi
  cat <<'EOT'
 V....D h264_qsv
 V....D hevc_qsv
 V....D h264_nvenc
 V....D hevc_nvenc
 V....D h264_vaapi
 V....D hevc_vaapi
 V..... libx264
 V..... libx265
EOT
  exit 0
fi
if [[ " $* " == *" -f lavfi "* && " $* " == *" -frames:v 1 "* ]]; then
  exit 0
fi
if [[ " $* " == *"/media/test.mkv"* ]]; then
  cat >&2 <<'EOT'
Input #0, matroska,webm, from '/tmp/media/test.mkv':
  Duration: 02:09:14.33, start: 0.000000, bitrate: 2151 kb/s
  Stream #0:0(eng): Video: h264 (High), yuv420p, 720x480 [SAR 32:27 DAR 16:9], 23.98 fps, 23.98 tbr
  Stream #0:1(eng): Audio: ac3, 48000 Hz, 5.1(side), fltp, 448 kb/s
  Stream #0:2(eng): Subtitle: dvd_subtitle
EOT
  exit 1
fi
printf 'FAKE_FFMPEG_ARGS:'
printf ' <%s>' "$@"
printf '\n'
while IFS= read -r line; do printf 'FAKE_STDIN:<%s>\n' "$line"; done
SH
chmod +x "$TMP/ffmpeg.real"
cat > "$TMP/ffprobe" <<'SH'
#!/usr/bin/env bash
echo 'stream|index=0|codec_name=h264|codec_type=video|width=1920|height=1080|avg_frame_rate=30000/1001'
echo 'stream|index=1|codec_name=ac3|codec_type=audio'
echo 'format|format_name=mpegts'
SH
chmod +x "$TMP/ffprobe"
cp "$ROOT/ffmpeg.real.ini" "$TMP/ffmpeg.real.ini"
# The shipped plugin payload is intentionally inert until the Standard plugin
# completes installation. Unit tests opt in explicitly so a secure release
# default is not weakened merely to exercise runtime behavior.
sed -i '/^\[general\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/ffmpeg.real.ini"
grep -q '^cached_probesize=524288$' "$TMP/ffmpeg.real.ini"
grep -q '^cached_analyzeduration=500000$' "$TMP/ffmpeg.real.ini"
grep -q '^cached_max_probe_packets=1024$' "$TMP/ffmpeg.real.ini"
# Force deterministic HW backend; explicit backend trusts the compiled encoder list.
sed -i 's/^backend=auto$/backend=qsv/' "$TMP/ffmpeg.real.ini"
# These fixtures replace ffmpeg.real repeatedly with processes that exist only
# to exercise stdin control and process-group teardown.  Hardware preflight has
# separate coverage below; running it here would consume the lifecycle timeout
# before the process under test is started.
sed -i 's/^preflight_hardware_encode=true$/preflight_hardware_encode=false/' "$TMP/ffmpeg.real.ini"
# Control/teardown tests use a one-byte synthetic TS with no video headers.
# The active-video readiness gate has its own integration coverage and would
# intentionally delay launching the fake child used by these unit tests.
sed -i 's/^video_ready_gate=true$/video_ready_gate=false/' "$TMP/ffmpeg.real.ini"
mkdir -p "$TMP/media"
printf '\x47' > "$TMP/media/test.ts"
printf '\x1a\x45\xdf\xa3' > "$TMP/media/test.mkv"

v="$($TMP/ffmpeg --mim-version)"
[[ "$v" == *"SageTV FFmpeg MIM $MIM_VERSION"* ]]
c="$($TMP/ffmpeg --mim-capabilities)"
[[ "$c" == *"\"mimVersion\":\"$MIM_VERSION\""* ]]
[[ "$c" == *'"dvdStreamTransform":true'* ]]
python3 - "$c" <<'PY'
import json
import sys

caps = json.loads(sys.argv[1])
assert caps["platform"] == "linux-x64"
assert caps["ownedDirectStreams"] is True
assert caps["responsiveHlsRevision"] == 1
assert caps["selectedBackend"] in {"qsv", "nvenc", "vaapi", "software", "unavailable"}
assert "ffmpegVersion" in caps
assert list(caps["backends"]) == ["vaapi", "qsv", "nvenc", "amf", "d3d12va", "software"]
for name, state in caps["backends"].items():
    assert set(state) == {"encoder", "compiled", "devicePresent", "preflight", "usable"}
    assert isinstance(state["encoder"], str)
    assert isinstance(state["compiled"], bool)
    assert isinstance(state["devicePresent"], bool)
    assert state["preflight"] is None or isinstance(state["preflight"], bool)
    assert isinstance(state["usable"], bool)
assert caps["backends"]["software"]["compiled"] is True
assert caps["backends"]["software"]["devicePresent"] is True
assert caps["backends"]["software"]["usable"] is True
PY

# Capability discovery must honor an alternate live INI, remain available
# while MIM is disabled, and describe a missing real FFmpeg without crashing.
cp "$TMP/ffmpeg.real.ini" "$TMP/disabled.ini"
sed -i 's/^enabled=true$/enabled=false/' "$TMP/disabled.ini"
c="$(SAGETV_FFMPEG_MIM_INI="$TMP/disabled.ini" "$TMP/ffmpeg" --mim-capabilities)"
[[ "$c" == *"\"mimVersion\":\"$MIM_VERSION\""* ]]
mkdir -p "$TMP/missing-real"
cp "$TMP/ffmpeg" "$TMP/missing-real/ffmpeg"
cp "$TMP/ffmpeg.real.ini" "$TMP/missing-real/ffmpeg.real.ini"
c="$($TMP/missing-real/ffmpeg --mim-capabilities)"
python3 - "$c" <<'PY'
import json
import sys

caps = json.loads(sys.argv[1])
assert caps["ffmpegVersion"] == ""
assert caps["selectedBackend"] == "unavailable"
assert all(not state["usable"] for state in caps["backends"].values())
PY
s="$($TMP/ffmpeg --mim-status)"
[[ "$s" == *'"activeJobs":[]'* ]]
[[ "$s" == *'"lastJob":null'* ]]
[[ "$s" == *'"lastTranscodeJob":null'* ]]

# Management command must be untouched.
d="$($TMP/ffmpeg --mim-dry-run -version)"
[[ "$d" == *"ffmpeg.real -version"* ]]
d="$($TMP/ffmpeg --mim-dry-run --version)"
[[ "$d" == *"ffmpeg.real -version"* ]]
[[ "$d" != *" --version"* ]]
[[ "$d" != *"probesize"* ]]

# A stock-compatible Standard plugin advertises a loopback listener by placing
# a validated slot in the shared status directory. A realtime transcode claims
# exactly one slot, adds a separate original-video stream-copy output, records
# only the non-secret port in status, and removes its claim on teardown. With
# no slot, the established command remains unchanged.
CAPTION_POOL="$TMP/cache/status/caption-pool"
mkdir -p "$CAPTION_POOL"
CAPTION_TOKEN=0123456789abcdef0123456789abcdef
# TRANSPORT-005: actual tap custody, not merely an installed plugin, permits GPU decode.
sed -i 's/^hardware_decode=false$/hardware_decode=true/' "$TMP/ffmpeg.real.ini"
sed -i '/^\[caption_side_channel\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/ffmpeg.real.ini"
touch "$CAPTION_POOL/available-39001-$CAPTION_TOKEN.slot"
side="$({ sleep .2; printf 'STOP\n'; } | $TMP/ffmpeg -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
[[ "$side" == *"<-map> <0:v:0?> <-c:v> <copy> <-an> <-sn> <-dn> <-f> <mpegts> <udp://127.0.0.1:39001?pkt_size=1316&buffer_size=1048576&connect=0>"* ]]
[[ ! -e "$CAPTION_POOL/available-39001-$CAPTION_TOKEN.slot" ]]
! compgen -G "$CAPTION_POOL/job-*.slot" >/dev/null
s="$($TMP/ffmpeg --mim-status)"
[[ "$s" == *'"captionSideChannel":true'* ]]
[[ "$s" == *'"captionPort":39001'* ]]
[[ "$s" == *'"hardwareDecode":true'* ]]
[[ "$side" == *"<-hwaccel> <qsv>"* ]]
[[ "$side" == *"deinterlace_qsv"* ]]
[[ "$side" != *"yadif"* ]]
[[ "$s" != *"$CAPTION_TOKEN"* ]]
grep -q 'caption-side-channel: claimed loopback port=39001' "$TMP/ffmpeg.real.log"
grep -q 'caption-side-channel: released loopback port=39001' "$TMP/ffmpeg.real.log"
side="$({ sleep .2; printf 'STOP\n'; } | $TMP/ffmpeg -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
[[ "$side" != *"udp://127.0.0.1:"* ]]
[[ "$side" != *"<-hwaccel> <qsv>"* ]]

# Negotiated Vibe profiles can wait for a seek replacement reservation. A
# delayed advertisement must select the same caption-safe GPU pipeline; the
# private hint cannot leak into FFmpeg. Missing slots retain safe fallback.
(sleep .3; touch "$CAPTION_POOL/available-39001-$CAPTION_TOKEN.slot") &
advertiser=$!
side="$({ sleep 1; printf 'STOP\n'; } | $TMP/ffmpeg -sagetvwaitcaption -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
wait "$advertiser"
[[ "$side" == *"<-hwaccel> <qsv>"* && "$side" == *"udp://127.0.0.1:39001"* ]]
[[ "$side" != *"sagetvwaitcaption"* ]]
! compgen -G "$CAPTION_POOL/job-*.slot" >/dev/null
side="$({ sleep 3; printf 'STOP\n'; } | $TMP/ffmpeg -sagetvwaitcaption -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
[[ "$side" != *"<-hwaccel> <qsv>"* && "$side" != *"sagetvwaitcaption"* ]]

# SageTV-specific -dumpmetadata must be translated for modern FFmpeg rather
# than passed through as an unknown option.  SageTV intentionally requests
# -v 2, so MIM forces info logging to expose Input/Duration/Stream lines.
d="$($TMP/ffmpeg --mim-dry-run -priority idle -dumpmetadata -v 2 -i "$TMP/media/test.ts")"
[[ "$d" == *"backend=metadata"* ]]
[[ "$d" != *"-dumpmetadata"* ]]
[[ "$d" != *"-priority"* ]]
[[ "$d" == *"-loglevel info"* ]]
[[ "$d" == *"-i $TMP/media/test.ts"* ]]
[[ -f "$TMP/ffmpeg.real.log" ]]
grep -Fq "mim-start version=$MIM_VERSION" "$TMP/ffmpeg.real.log"

# Modern FFmpeg emits colon-delimited stream indexes. Stock SageTV's
# FormatParser accepts the historical dot-delimited form, so only metadata
# output must be adapted while preserving its container and duration text.
set +e
metadata="$($TMP/ffmpeg -dumpmetadata -v 2 -i "$TMP/media/test.mkv" 2>&1)"
metadata_rc=$?
set -e
[[ $metadata_rc -eq 1 ]]
[[ "$metadata" == *"Input #0, matroska,webm, from"* ]]
[[ "$metadata" == *"Duration: 02:09:14.33"* ]]
[[ "$metadata" == *"Stream #0.0(eng): Video: h264"* ]]
[[ "$metadata" == *"Stream #0.1(eng): Audio: ac3"* ]]
[[ "$metadata" == *"Stream #0.2(eng): Subtitle: dvd_subtitle"* ]]
[[ "$metadata" != *"Stream #0:0"* ]]

# Metadata compatibility is a protocol requirement, not a logging feature.
# Disabling child-stderr logging must therefore retain the adapter.
cp "$TMP/ffmpeg.real.ini" "$TMP/ffmpeg.no-stderr-log.ini"
sed -i 's/^log_ffmpeg_stderr=true$/log_ffmpeg_stderr=false/' "$TMP/ffmpeg.no-stderr-log.ini"
set +e
metadata="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.no-stderr-log.ini" \
  "$TMP/ffmpeg" -dumpmetadata -v 2 -i "$TMP/media/test.mkv" 2>&1)"
metadata_rc=$?
set -e
[[ $metadata_rc -eq 1 ]]
[[ "$metadata" == *"Stream #0.0(eng): Video: h264"* ]]
[[ "$metadata" != *"Stream #0:0"* ]]

# SageTV's private thumbnail frame-selection switches were removed upstream.
# MIM must drop their option/value pairs while preserving the ordinary MJPEG
# thumbnail command on modern FFmpeg.
d="$($TMP/ffmpeg --mim-dry-run -y -priority idle -skip_frame nokey -i "$TMP/media/test.ts" -f mjpeg -deinterlace -vf crop=0:8:0:0,scale=512:288 -vframes 1 -an -minpixvar 300 -minpixnumframes 150 -vsync 0 "$TMP/thumb.jpg")"
[[ "$d" == *"backend=passthrough"* ]]
[[ "$d" != *"minpixvar"* ]]
[[ "$d" != *"minpixnumframes"* ]]
[[ "$d" != *"-vsync"* ]]
[[ "$d" != *"-deinterlace"* ]]
[[ "$d" != *"-priority"* ]]
[[ "$d" == *"-fps_mode passthrough"* ]]
[[ "$d" == *"-vf yadif,crop=iw:ih-8:0:8,scale=512:288"* ]]
[[ "$d" == *"-f mjpeg"* ]]
[[ "$d" == *"-vframes 1"* ]]
d="$($TMP/ffmpeg --mim-dry-run -y -i "$TMP/media/test.ts" -f mjpeg -vframes 1 -an -minpixenergy 1 -vsync 0 "$TMP/thumb-fallback.jpg")"
[[ "$d" != *"minpixenergy"* ]]
[[ "$d" != *"-vsync"* ]]
[[ "$d" == *"-fps_mode passthrough"* ]]
[[ "$d" == *"$TMP/thumb-fallback.jpg"* ]]
grep -q 'compat: removed obsolete SageTV thumbnail frame-selection options' "$TMP/ffmpeg.real.log"
grep -q 'compat: translated legacy -vsync to -fps_mode passthrough' "$TMP/ffmpeg.real.log"
grep -q 'compat: translated legacy thumbnail -deinterlace to yadif' "$TMP/ffmpeg.real.log"
grep -q 'compat: translated legacy SageTV thumbnail crop order' "$TMP/ffmpeg.real.log"
grep -q 'compat: translated legacy SageTV -priority to child process scheduling' "$TMP/ffmpeg.real.log"

# Fixed MiniPlayer jobs carry the same private priority option. It must be
# removed before backend selection and must never reach modern FFmpeg.
d="$($TMP/ffmpeg --mim-dry-run -v 3 -y -threads 2 -sn -vsync 0 -async 1 -stdinctrl -i "$TMP/media/test.ts" -threads 7 -f mpegts -vcodec mpeg4 -b 4000000 -r 29.97 -s 1920x1080 -g 300 -bf 0 -acodec aac -ab 128000 -ar 48000 -ac 2 -packetsize 1024 -aspect 16:9 -deinterlace -muxrate 2000000 -rc_init_cplx 130 -maxrate 4000000 -minrate 0 -bufsize 4000000 -mbd 2 -priority belownormal -)"
[[ "$d" != *"-priority"* ]]
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]
[[ "$d" != *"-sn"* ]]
# No original map: retain FFmpeg automatic A/V selection. A subtitle-only map
# would suppress A/V as soon as a real DVB/Teletext subtitle is discovered.
[[ "$d" != *"-map 0:s?"* ]]
[[ "$d" == *"-c:s copy"* ]]

# Existing explicit A/V mappings are retained and may safely include every
# optional subtitle stream. No invented video/audio selectors are allowed.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -sn -i "$TMP/media/test.ts" -map 0:0 -map 0:1 -f mpegts -vcodec mpeg4 -acodec aac -)"
[[ "$d" == *"-map 0:0"* && "$d" == *"-map 0:1"* && "$d" == *"-map 0:s?"* ]]
grep -q 'compat: preserved MPEG-TS DVB/Teletext subtitle streams' "$TMP/ffmpeg.real.log"

# Subtitle preservation is narrowly scoped to MPEG-TS output. A legacy
# Matroska Fixed profile must retain SageTV's explicit subtitle suppression.
d="$($TMP/ffmpeg --mim-dry-run -v 3 -y -sn -stdinctrl -i "$TMP/media/test.ts" -f matroska -vcodec mpeg4 -acodec aac -)"
[[ "$d" == *"-sn"* ]]
[[ "$d" != *"-map 0:s?"* ]]
[[ "$d" != *"-c:s copy"* ]]

# The stock-compatible Standard plugin marks its independently owned Android
# media session explicitly. MIM must recognize that bounded job, remove the
# private marker before invoking FFmpeg, preserve the caller's HLS/MPEG-TS
# contract, and distinguish copy from transcode without changing unrelated
# FFmpeg commands.
d="$($TMP/ffmpeg --mim-dry-run -sagetvdirect -re -i "$TMP/media/test.ts" -map '0:v:0?' -map '0:a?' -map '0:s?' -c:v copy -c:a copy -c:s copy -f hls -hls_segment_type mpegts "$TMP/direct-copy.m3u8")"
[[ "$d" == *"backend=copy"* ]]
[[ "$d" != *"-sagetvdirect"* ]]
[[ "$d" == *"-c:v copy"* ]]
[[ "$d" == *"-c:a copy"* ]]
[[ "$d" == *"-c:s copy"* ]]
[[ "$d" == *"-f hls"* ]]
[[ "$d" == *"-hls_segment_type mpegts"* ]]
[[ "$d" != *"h264_qsv"* ]]

# Windows-owned Direct/DVD sessions keep the selected QSV hardware encoder but
# default to the compatibility decode/deinterlace path. Real Haswell drivers
# can pass encoder preflight and then reject the first 1080i QSV texture pool.
# This OS-scoped default prevents a silent Pull fallback while retaining an
# explicit opt-in for newer Windows hardware that passes representative media.
cp "$TMP/ffmpeg.real.ini" "$TMP/ffmpeg.windows-direct.ini"
sed -i 's/^force_platform=auto$/force_platform=windows-x64/' "$TMP/ffmpeg.windows-direct.ini"
# The platform override intentionally exercises Windows policy while this unit
# test itself runs on Linux. Mirror the configured Windows relative filenames
# so executable resolution remains part of the test rather than being bypassed.
cp "$TMP/ffmpeg.real" "$TMP/.\\ffmpeg.real.exe"
cp "$TMP/ffprobe" "$TMP/.\\ffprobe.exe"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.windows-direct.ini" "$TMP/ffmpeg" --mim-dry-run -sagetvdirect -stdinctrl -re -i "$TMP/media/test.ts" -map '0:v:0?' -map '0:a?' -map '0:s?' -c:v libx264 -c:a ac3 -c:s copy -f segment "$TMP/windows-direct.m3u8")"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" != *"-sagetvdirect"* ]]
[[ "$d" != *"-sagetvdeinterlace"* ]]
[[ "$d" != *"-hwaccel qsv"* ]]
[[ "$d" != *"-hwaccel_output_format qsv"* ]]
[[ "$d" == *"-vf yadif=deint=interlaced,format=nv12"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]

d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.windows-direct.ini" "$TMP/ffmpeg" --mim-dry-run -sagetvdirect -sagetvdeinterlace on -stdinctrl -re -i "$TMP/media/test.ts" -map '0:v:0?' -map '0:a?' -c:v libx264 -c:a ac3 -f segment "$TMP/windows-direct-deinterlace-on.m3u8")"
[[ "$d" != *"-sagetvdeinterlace"* ]]
[[ "$d" != *"-hwaccel qsv"* ]]
[[ "$d" == *"-vf yadif=deint=interlaced,format=nv12"* ]]

# Explicit Direct deinterlace Off removes the quarantined Windows VPP stage
# and therefore permits the otherwise validated QSV decode->encode path.
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.windows-direct.ini" "$TMP/ffmpeg" --mim-dry-run -sagetvdirect -sagetvdeinterlace off -stdinctrl -re -i "$TMP/media/test.ts" -map '0:v:0?' -map '0:a?' -c:v libx264 -c:a ac3 -f segment "$TMP/windows-direct-no-deinterlace.m3u8")"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" != *"-sagetvdeinterlace"* ]]
[[ "$d" == *"-hwaccel qsv"* ]]
[[ "$d" == *"-hwaccel_output_format qsv"* ]]
[[ "$d" != *"deinterlace_qsv"* ]]
[[ "$d" != *"yadif="* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]

sed -i 's/^windows_direct_hardware_decode=false$/windows_direct_hardware_decode=true/' "$TMP/ffmpeg.windows-direct.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.windows-direct.ini" "$TMP/ffmpeg" --mim-dry-run -sagetvdirect -stdinctrl -re -i "$TMP/media/test.ts" -map '0:v:0?' -map '0:a?' -c:v libx264 -c:a ac3 -f segment "$TMP/windows-direct-full-gpu.m3u8")"
[[ "$d" == *"-hwaccel qsv"* ]]
[[ "$d" == *"-hwaccel_output_format qsv"* ]]
[[ "$d" == *"-vf deinterlace_qsv"* ]]
grep -q 'compat: SageTV plugin-owned direct media session enabled' "$TMP/ffmpeg.real.log"

d="$($TMP/ffmpeg --mim-dry-run -sagetvdirect -stdinctrl -re -i "$TMP/media/test.ts" -map '0:v:0?' -map '0:a?' -map '0:s?' -c:v libx264 -c:a ac3 -c:s copy -f hls -hls_segment_type mpegts "$TMP/direct-transcode.m3u8")"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" != *"-sagetvdirect"* ]]
[[ "$d" == *"-hwaccel qsv"* ]]
[[ "$d" == *"-hwaccel_device hw"* ]]
[[ "$d" == *"-hwaccel_output_format qsv"* ]]
[[ "$d" == *"-vf deinterlace_qsv"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]
[[ "$d" == *"-c:a ac3"* ]]
[[ "$d" == *"-c:s copy"* ]]
[[ "$d" == *"-f hls"* ]]
[[ "$d" == *"-hls_segment_type mpegts"* ]]

# The explicit DISC stream marker makes a VM-produced MPEG-PS pipe a SageTV
# transcode job without sharing stdin with -stdinctrl. Input and output -f
# options must remain on their respective sides of -i.
d="$("$TMP/ffmpeg" --mim-dry-run -sagetvdiscstream -f mpeg -i - -map 0:v:0 -map '0:a?' -map '0:s?' -vcodec mpeg4 -acodec copy -c:s dvbsub -f mpegts -)"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" != *"-sagetvdiscstream"* ]]
[[ "$d" == *"-f mpeg "* ]]
[[ "$d" == *"-i -"* ]]
[[ "$d" == *"-f mpegts -"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]
[[ "$d" == *"-c:s dvbsub"* ]]
[[ "$d" == *"-hwaccel qsv"* ]]
[[ "$d" == *"-hwaccel_device hw"* ]]
[[ "$d" == *"-hwaccel_output_format qsv"* ]]
[[ "$d" == *"-vf deinterlace_qsv"* ]]

# A normal non-SageTV encode command remains transparent even if it uses a mapped codec.
d="$($TMP/ffmpeg --mim-dry-run -i "$TMP/media/test.ts" -c:v libx264 -f null -)"
[[ "$d" == *"backend=passthrough"* ]]
[[ "$d" == *"-c:v libx264"* ]]
[[ "$d" != *"h264_qsv"* ]]

# Growing live inputs use caption-preserving software decode with QSV filtering
# and encoding. This avoids the unstable growing-file QSV decoder without
# falling back to CPU encoding.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -activefile -vsync 0 -async 1 -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4000k -g 300 -bf 2 -rc_init_cplx 197 -minrate 0 -mbd 2 -muxrate 8000000 -f mpegts -)"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" == *"-sagetvratectrl"* ]]
[[ "$d" == *"-follow 1"* ]]
[[ "$d" == *"-probesize 5000000"* ]]
[[ "$d" == *"-analyzeduration 5000000"* ]]
[[ "$d" != *"-activefile"* ]]
[[ "$d" != *"-stdinctrl"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]
[[ "$d" != *"-vsync"* ]]
[[ "$d" != *"-async "* ]]
[[ "$d" != *"-rc_init_cplx"* ]]
[[ "$d" != *"-minrate"* ]]
[[ "$d" != *"-mbd"* ]]
[[ "$d" != *"-muxrate"* ]]
[[ "$d" == *"-b:v 4000k"* ]]
# QSV encode needs the device, but caption-safe software decode must not use
# the QSV decoder/hwaccel input path.
[[ "$d" == *"-init_hw_device qsv:hw,child_device=/dev/dri/renderD128"* ]]
[[ "$d" != *"-hwaccel qsv"* ]]
[[ "$d" == *"-vf yadif=deint=interlaced,format=nv12"* ]]
[[ "$d" != *"hwupload"* ]]
[[ "$d" != *"scale_qsv"* ]]
[[ "$d" == *"-bf 0"* ]]
[[ "$d" == *"-g 60"* ]]
[[ "$d" == *"-flush_packets 1"* ]]
[[ "$d" == *"-mpegts_flags +initial_discontinuity+resend_headers"* ]]
[[ "$d" == *"-a53cc 1"* ]]
[[ "$d" == *"-maxrate 6M"* ]]
[[ "$d" == *"-bufsize 12M"* ]]


# Regression from live MiniPlayer fixed-push failure: SageTV explicitly requested
# Matroska + MP2 mono.  Hardware mapping may replace only the video encoder; it
# must not silently change the wire contract to MPEG-TS + copied AC3.
d="$($TMP/ffmpeg --mim-dry-run -v 3 -y -threads 2 -sn -vsync 0 -async 1 -stdinctrl -i "$TMP/media/test.ts" -threads 5 -f matroska -vcodec mpeg4 -b 1000000 -r 29.97 -s 720x480 -g 300 -bf 0 -acodec mp2 -ab 112000 -ar 48000 -ac 1 -packetsize 1024 -aspect 16:9 -muxrate 2000000 -rc_init_cplx 197 -maxrate 1000000 -minrate 0 -bufsize 1000000 -mbd 2 -)"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]
[[ "$d" == *"-f matroska"* ]]
[[ "$d" == *"-acodec mp2"* ]]
[[ "$d" == *"-ab 112000"* ]]
[[ "$d" == *"-ar 48000"* ]]
[[ "$d" == *"-ac 1"* ]]
[[ "$d" != *"-c:a copy"* ]]
[[ "$d" != *"-mpegts_flags"* ]]
[[ "$d" != *"-muxpreload"* ]]
[[ "$d" != *"-muxdelay"* ]]

# Current SageTV Core still spells its AAC request as the removed libfaac
# encoder. MIM must retain AAC on the wire but use modern FFmpeg's native name.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -f mpegts -vcodec mpeg4 -b 4000000 -acodec libfaac -ab 128000 -ar 48000 -ac 2 -)"
[[ "$d" == *"-c:a aac"* ]]
[[ "$d" != *"libfaac"* ]]
[[ "$d" == *"-ab 128000"* ]]
[[ "$d" == *"-ar 48000"* ]]
[[ "$d" == *"-ac 2"* ]]

# Completed MPEG-TS seeks must preserve SageTV's exact requested time by
# default. A hidden five-second preroll caused the SageTV timeline and A/53
# captions to lag the generated video's visible clock by approximately five
# seconds even though standalone playback of the source was synchronized.
d="$($TMP/ffmpeg --mim-dry-run -ss 120 -stdinctrl -i "$TMP/media/test.ts" -f mpegts -vcodec mpeg4 -b 4000000 -acodec aac -)"
[[ "$d" == *"-ss 120"* ]]
[[ "$d" == *"-i $TMP/media/test.ts"* ]]
[[ "$d" != *"-ss 115"* ]]
[[ "$d" != *"-ss 5"* ]]
[[ "$d" == *"-mpegts_flags +initial_discontinuity+resend_headers"* ]]

# Retain the old preroll only as an explicit compatibility option for a known
# decoder/GPU that cannot start at the requested point.
cp "$TMP/ffmpeg.real.ini" "$TMP/ffmpeg.preroll.ini"
sed -i 's/^completed_mpegts_preroll=false$/completed_mpegts_preroll=true/' "$TMP/ffmpeg.preroll.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.preroll.ini" "$TMP/ffmpeg" --mim-dry-run -ss 120 -stdinctrl -i "$TMP/media/test.ts" -f mpegts -vcodec mpeg4 -b 4000000 -acodec aac -)"
[[ "$d" == *"-ss 115"* ]]
[[ "$d" == *"-ss 5"* ]]

# Growing files must not receive completed-file seek rewriting.
d="$($TMP/ffmpeg --mim-dry-run -ss 120 -stdinctrl -activefile -i "$TMP/media/test.ts" -f mpegts -vcodec mpeg4 -b 4000000 -acodec aac -)"
[[ "$d" == *"-ss 120"* ]]
[[ "$d" != *"-ss 115"* ]]

# Native H.264 software request maps to H.264 hardware.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -c:v libx264 -b:v 2M -f mpegts -)"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]

# Native HEVC software request maps to HEVC hardware, not H.264.
# Responsive HLS applies QSV IDR only to the negotiated Direct segment/M3U8
# transcode. The private flag never reaches FFmpeg or leaks into other modes.
for scope in responsive legacy copy ts; do
  extra=(); codec=libx264; format=segment
  [[ "$scope" != legacy ]] && extra+=(-sagetvresponsivehls)
  [[ "$scope" == copy ]] && codec=copy
  [[ "$scope" == ts ]] && format=mpegts
  d="$($TMP/ffmpeg --mim-dry-run -sagetvdirect "${extra[@]}" -re -readrate_initial_burst 6 -i "$TMP/media/test.ts" -c:v "$codec" -b:v 2M -force_key_frames 'expr:gte(t,n_forced*1)' -f "$format" -segment_list_type m3u8 -segment_time 1 -segment_list "$TMP/stream.m3u8" "$TMP/seg_%06d.ts")"
  [[ "$d" != *'-sagetvresponsivehls'* ]]
  if [[ "$scope" == responsive ]]; then
    [[ "$d" == *'-forced_idr 1'* && "$d" == *'-c:v h264_qsv'* ]]
    [[ "$d" == *'-readrate_initial_burst 6'* && "$d" == *'-segment_time 1'* ]]
  else [[ "$d" != *'-forced_idr'* ]]; fi
done

# Native HEVC software request maps to HEVC hardware, not H.264.
for backend in software vaapi nvenc; do
  sed "s/^backend=qsv$/backend=$backend/" "$TMP/ffmpeg.real.ini" > "$TMP/hls-$backend.ini"
  d="$(SAGETV_FFMPEG_MIM_INI="$TMP/hls-$backend.ini" "$TMP/ffmpeg" --mim-dry-run -sagetvdirect -sagetvresponsivehls -i "$TMP/media/test.ts" -c:v libx264 -b:v 2M -f segment -segment_list_type m3u8 -segment_time 1 -segment_list "$TMP/stream.m3u8" "$TMP/seg_%06d.ts")"
  [[ "$d" != *'-forced_idr'* && "$d" != *'-sagetvresponsivehls'* ]]
done

# Native HEVC software request maps to HEVC hardware, not H.264.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -c:v libx265 -b:v 2M -f mpegts -)"
[[ "$d" == *"backend=qsv"* ]]
[[ "$d" == *"-c:v hevc_qsv"* ]]

# Local stv:// must map to a local file path.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i stv://localhost//tmp/example.ts -vcodec mpeg4 -b 1M -f mpegts -)"
[[ "$d" == *"-i /tmp/example.ts"* ]]
[[ "$d" == *"-c:v h264_qsv"* ]]

# Recognized SageTV media job with no software-transcode trigger defaults to full stream copy.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -c:v copy -c:a copy -f mpegts -)"
[[ "$d" == *"backend=copy"* ]]
[[ "$d" == *"-c:v copy"* ]]
[[ "$d" == *"-c:a copy"* ]]
[[ "$d" != *"-sagetvratectrl"* ]]
[[ "$d" != *"-probesize"* ]]

# Even if SageTV supplied old encode tuning without a mapped video encoder request,
# copy policy strips encode/filter-only options rather than accidentally transcoding.
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -b:v 3M -g 250 -bf 2 -vf scale=1280:720 -f mpegts -)"
[[ "$d" == *"backend=copy"* ]]
[[ "$d" == *"-c:v copy"* ]]
[[ "$d" == *"-c:a copy"* ]]
[[ "$d" != *"-b:v 3M"* ]]
[[ "$d" != *"-g 250"* ]]
[[ "$d" != *"-bf 2"* ]]
[[ "$d" != *"-vf"* ]]

# Stock MiniPlayer's imported-Matroska compatibility command omits -vcodec and
# requests the historical DVD muxer. The no-trigger copy path must still apply
# the configured dvd->MPEG-TS remux mapping; copied H.264 cannot be written to
# a DVD program stream and used to produce a black player with zero media bytes.
d="$($TMP/ffmpeg --mim-dry-run -v 3 -y -threads 2 -sn -vsync 1 -async 100 \
  -stdinctrl -i "$TMP/media/test.mkv" -threads 5 -f dvd -b 2000000 -g 3 -bf 0 \
  -acodec mp2 -ab 128000 -ar 48000 -ac 2 -s 352x240 -r 29.97 \
  -map 0:0 -map 0:1 -)"
[[ "$d" == *"backend=copy"* ]]
[[ "$d" == *"-c:v copy"* ]]
[[ "$d" == *"-c:a copy"* ]]
[[ "$d" == *"-f mpegts"* ]]
[[ "$d" != *"-f dvd"* ]]
[[ "$d" != *"-fps_mode"* ]]
[[ "$d" != *"-async "* ]]
[[ "$d" != *"-s 352x240"* ]]
[[ "$d" != *"-r 29.97"* ]]

# Caption preservation deliberately keeps GPU filtering/encoding but decodes in
# software because hardware MPEG-2 decode can drop A/53 frame side data.
cp "$ROOT/ffmpeg.real.ini" "$TMP/ffmpeg.hwdecode.ini"
sed -i '/^\[general\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/ffmpeg.hwdecode.ini"
sed -i 's/^backend=auto$/backend=qsv/' "$TMP/ffmpeg.hwdecode.ini"
sed -i 's/^hardware_decode=false$/hardware_decode=true/' "$TMP/ffmpeg.hwdecode.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.hwdecode.ini" "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -s 1280x720 -b 4M -f mpegts -)"
[[ "$d" == *"-init_hw_device qsv:hw,child_device=/dev/dri/renderD128"* ]]
[[ "$d" != *"-hwaccel qsv"* ]]
[[ "$d" != *"-hwaccel_device hw"* ]]
[[ "$d" != *"-hwaccel_output_format qsv"* ]]
[[ "$d" == *"-vf yadif=deint=interlaced,scale=w=1280:h=720,format=nv12"* ]]
[[ "$d" != *"hwupload"* ]]
[[ "$d" != *"scale_qsv"* ]]
[[ "$d" != *"-s 1280x720"* ]]

# Operators may explicitly disable the cross-vendor caption decode policy for
# full GPU decode validation. That path remains available and uses
# hardware-native filters.
sed -i 's/^caption_software_decode=true$/caption_software_decode=false/' "$TMP/ffmpeg.hwdecode.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.hwdecode.ini" "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -s 1280x720 -b 4M -f mpegts -)"
[[ "$d" == *"-hwaccel qsv"* ]]
[[ "$d" == *"-hwaccel_device hw"* ]]
[[ "$d" == *"-hwaccel_output_format qsv"* ]]
[[ "$d" == *"-vf deinterlace_qsv,scale_qsv=w=1280:h=720"* ]]

# NVENC retains GPU encode but defaults to caption-preserving software decode.
cp "$ROOT/ffmpeg.real.ini" "$TMP/ffmpeg.nvenc.ini"
sed -i '/^\[general\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/ffmpeg.nvenc.ini"
sed -i 's/^backend=auto$/backend=nvenc/' "$TMP/ffmpeg.nvenc.ini"
sed -i 's/^hardware_decode=false$/hardware_decode=true/' "$TMP/ffmpeg.nvenc.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.nvenc.ini" "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -s 1280x720 -b 4M -f mpegts -)"
[[ "$d" == *"backend=nvenc"* ]]
[[ "$d" != *"-hwaccel cuda"* ]]
[[ "$d" == *"-c:v h264_nvenc"* ]]
[[ "$d" == *"-a53cc 1"* ]]

# With caption preservation explicitly disabled, NVDEC produces CUDA frames;
# hardware decode + scale must stay entirely on CUDA filters.
sed -i 's/^caption_software_decode=true$/caption_software_decode=false/' "$TMP/ffmpeg.nvenc.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.nvenc.ini" "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -s 1280x720 -b 4M -f mpegts -)"
[[ "$d" == *"-hwaccel cuda"* ]]
[[ "$d" == *"-hwaccel_output_format cuda"* ]]
[[ "$d" == *"-c:v h264_nvenc"* ]]
[[ "$d" == *"-vf yadif_cuda=deint=interlaced,scale_cuda=w=1280:h=720"* ]]
[[ "$d" != *"-s 1280x720"* ]]

# VAAPI encode after software decode needs a device plus format/upload chain.
# Merely selecting h264_vaapi with system-memory frames fails before video is
# emitted, which previously presented as audio-only playback.
cp "$ROOT/ffmpeg.real.ini" "$TMP/ffmpeg.vaapi-sw.ini"
sed -i '/^\[general\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/ffmpeg.vaapi-sw.ini"
sed -i 's/^backend=auto$/backend=vaapi/' "$TMP/ffmpeg.vaapi-sw.ini"
sed -i 's/^hardware_decode=true$/hardware_decode=false/' "$TMP/ffmpeg.vaapi-sw.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.vaapi-sw.ini" "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -s 1280x720 -b 4M -f mpegts -)"
[[ "$d" == *"backend=vaapi"* ]]
[[ "$d" == *"-vaapi_device /dev/dri/renderD128"* ]]
[[ "$d" != *"-hwaccel vaapi"* ]]
[[ "$d" == *"-c:v h264_vaapi"* ]]
[[ "$d" == *"-vf yadif=deint=interlaced,format=nv12,hwupload,scale_vaapi=w=1280:h=720"* ]]
[[ "$d" == *"-a53cc 1"* ]]
[[ "$d" != *"-s 1280x720"* ]]

# Full VAAPI decode keeps the filters and encoder on VAAPI frames.
cp "$ROOT/ffmpeg.real.ini" "$TMP/ffmpeg.vaapi-hw.ini"
sed -i '/^\[general\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/ffmpeg.vaapi-hw.ini"
sed -i 's/^backend=auto$/backend=vaapi/' "$TMP/ffmpeg.vaapi-hw.ini"
sed -i 's/^hardware_decode=false$/hardware_decode=true/' "$TMP/ffmpeg.vaapi-hw.ini"
sed -i 's/^caption_software_decode=true$/caption_software_decode=false/' "$TMP/ffmpeg.vaapi-hw.ini"
d="$(SAGETV_FFMPEG_MIM_INI="$TMP/ffmpeg.vaapi-hw.ini" "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -s 1280x720 -b 4M -f mpegts -)"
[[ "$d" == *"-hwaccel vaapi"* ]]
[[ "$d" == *"-hwaccel_device /dev/dri/renderD128"* ]]
[[ "$d" == *"-hwaccel_output_format vaapi"* ]]
[[ "$d" == *"-vf deinterlace_vaapi=auto=1,scale_vaapi=w=1280:h=720"* ]]
[[ "$d" != *"-s 1280x720"* ]]

# If a requested/explicit hardware encoder is not actually present in the
# bundled FFmpeg capabilities, select the matching software encoder rather
# than copying, passing through, or emitting a command that cannot start.
rm -rf "$TMP/cache/capabilities"
d="$(MIM_TEST_SOFTWARE_ONLY=1 "$TMP/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
[[ "$d" == *"backend=software"* ]]
[[ "$d" == *"-c:v libx264"* ]]
[[ "$d" != *"-init_hw_device"* ]]
[[ "$d" != *"-hwaccel"* ]]
rm -rf "$TMP/cache/capabilities"

# Advertising a hardware encoder is insufficient: drivers can be installed
# while device/session initialization still fails.  A failed bounded preflight
# must fall back to software before SageTV starts a stream (the former failure
# mode produced audio-only or black-video playback).
mkdir -p "$TMP/preflight"
cp "$MIM" "$TMP/preflight/ffmpeg"
cp "$TMP/ffprobe" "$TMP/preflight/ffprobe"
cp "$ROOT/ffmpeg.real.ini" "$TMP/preflight/ffmpeg.real.ini"
sed -i '/^\[general\]$/,/^\[/ s/^enabled=false$/enabled=true/' "$TMP/preflight/ffmpeg.real.ini"
sed -i 's/^backend=auto$/backend=qsv/' "$TMP/preflight/ffmpeg.real.ini"
cat > "$TMP/preflight/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then
  printf ' V....D h264_qsv\n V..... libx264\n'
  exit 0
fi
if [[ " $* " == *" -f lavfi "* && " $* " == *" -frames:v 1 "* ]]; then
  echo 'simulated QSV session initialization failure' >&2
  exit 23
fi
exit 0
SH
chmod +x "$TMP/preflight/ffmpeg.real" "$TMP/preflight/ffprobe"
d="$("$TMP/preflight/ffmpeg" --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
[[ "$d" == *"backend=software"* ]]
[[ "$d" == *"-c:v libx264"* ]]
[[ "$d" != *"h264_qsv"* ]]
grep -q 'hardware preflight failed backend=qsv encoder=h264_qsv rc=23' "$TMP/preflight/ffmpeg.real.log"

# Verify live SageTV control handling on an actual transcode:
# videorateadapt is forwarded; inactivefile terminates stock-follow child.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
trap 'echo CHILD_TERM; exit 0' TERM
touch "$MIM_TEST_DIR/control.ready"
while IFS= read -r line; do
  echo "CHILD_STDIN:$line"
  [[ "$line" == "videorateadapt -500" ]] && touch "$MIM_TEST_DIR/control.received"
done
SH
chmod +x "$TMP/ffmpeg.real"
rm -rf "$TMP/cache"
rm -f "$TMP/control.ready" "$TMP/control.received"
ctrl="$({
  for _ in {1..100}; do [[ -f "$TMP/control.ready" ]] && break; sleep .01; done
  printf 'videorateadapt -500\n'
  for _ in {1..100}; do [[ -f "$TMP/control.received" ]] && break; sleep .01; done
  if [[ ! -f "$TMP/control.received" ]]; then
    echo "ERROR: fake FFmpeg did not receive videorateadapt" >&2
    [[ -f "$TMP/ffmpeg.real.log" ]] && cat "$TMP/ffmpeg.real.log" >&2
    exit 1
  fi
  printf 'inactivefile\n'
} | MIM_TEST_DIR="$TMP" "$TMP/ffmpeg" -stdinctrl -activefile -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - 2>&1)"
[[ "$ctrl" == *"CHILD_STDIN:videorateadapt -500"* ]]
[[ "$ctrl" == *"CHILD_TERM"* ]]

# v0.4.5 retains the crash containment: STOP must target the isolated FFmpeg process group,
# including helper descendants, without terminating the MIM/SageTV parent.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
trap 'touch "$MIM_TEST_DIR/direct.term"; exit 0' TERM
(
  trap 'touch "$MIM_TEST_DIR/descendant.term"; exit 0' TERM
  while :; do sleep 1; done
) &
while IFS= read -r line; do :; done
SH
chmod +x "$TMP/ffmpeg.real"
rm -f "$TMP/direct.term" "$TMP/descendant.term"
set +e
{ sleep .4; printf 'STOP\n'; } | MIM_TEST_DIR="$TMP" timeout 6 "$TMP/ffmpeg" -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - >/dev/null 2>&1
iso_rc=$?
set -e
[[ "$iso_rc" -eq 0 ]]
for _ in {1..30}; do
  [[ -f "$TMP/direct.term" && -f "$TMP/descendant.term" ]] && break
  sleep .05
done
[[ -f "$TMP/direct.term" ]]
[[ -f "$TMP/descendant.term" ]]
grep -q 'safety: ffmpeg child isolated' "$TMP/ffmpeg.real.log"
grep -q 'ffmpeg process-group pgid=' "$TMP/ffmpeg.real.log"


# MiniPlayer full-switch teardown: SageTV may close the MIM stdin
# without first writing STOP/QUIT. EOF must terminate the isolated FFmpeg
# process group, including descendants, so no old QSV transcode survives into
# the next MiniPlayer initialization.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
trap 'touch "$MIM_TEST_DIR/eof.direct.term"; exit 0' TERM
(
  trap 'touch "$MIM_TEST_DIR/eof.descendant.term"; exit 0' TERM
  while :; do sleep 1; done
) &
touch "$MIM_TEST_DIR/eof.ready"
while IFS= read -r line; do :; done
SH
chmod +x "$TMP/ffmpeg.real"
rm -f "$TMP/eof.direct.term" "$TMP/eof.descendant.term" "$TMP/eof.ready"
set +e
{ sleep .5; } | MIM_TEST_DIR="$TMP" timeout 6 "$TMP/ffmpeg" -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - >/dev/null 2>&1
eof_rc=$?
set -e
[[ "$eof_rc" -eq 0 ]]
for _ in {1..40}; do
  [[ -f "$TMP/eof.direct.term" && -f "$TMP/eof.descendant.term" ]] && break
  sleep .05
done
[[ -f "$TMP/eof.direct.term" ]]
[[ -f "$TMP/eof.descendant.term" ]]
grep -Eq 'control: stdin (EOF|HUP) -> terminate ffmpeg process-group' "$TMP/ffmpeg.real.log"

# SageTV/Java Process.destroy() is allowed to terminate the MIM itself. The MIM
# must catch SIGTERM, tear down/reap the isolated FFmpeg process group, and only
# then exit; FFmpeg and descendants must not be orphaned across a file switch.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
trap 'touch "$MIM_TEST_DIR/sig.direct.term"; exit 0' TERM
(
  trap 'touch "$MIM_TEST_DIR/sig.descendant.term"; exit 0' TERM
  while :; do sleep 1; done
) &
touch "$MIM_TEST_DIR/sig.ready"
while IFS= read -r line; do :; done
SH
chmod +x "$TMP/ffmpeg.real"
rm -f "$TMP/sig.direct.term" "$TMP/sig.descendant.term" "$TMP/sig.ready"
rm -f "$TMP/control.fifo"
mkfifo "$TMP/control.fifo"
exec 9<>"$TMP/control.fifo"
MIM_TEST_DIR="$TMP" "$TMP/ffmpeg" -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - <"$TMP/control.fifo" >/dev/null 2>&1 &
mim_pid=$!
for _ in {1..60}; do [[ -f "$TMP/sig.ready" ]] && break; sleep .05; done
[[ -f "$TMP/sig.ready" ]]
for _ in {1..40}; do
  s="$($TMP/ffmpeg --mim-status)"
  [[ "$s" == *'"activeJobs":[{'* ]] && break
  sleep .05
done
[[ "$s" == *'"backend":"qsv"'* ]]
[[ "$s" == *'"encoder":"h264_qsv"'* ]]
[[ "$s" == *'"hardwareEncode":true'* ]]
[[ "$s" == *'"state":"running"'* ]]
kill -TERM "$mim_pid"
set +e
wait "$mim_pid"
sig_rc=$?
set -e
exec 9>&-
[[ "$sig_rc" -eq 0 ]]
for _ in {1..40}; do
  [[ -f "$TMP/sig.direct.term" && -f "$TMP/sig.descendant.term" ]] && break
  sleep .05
done
[[ -f "$TMP/sig.direct.term" ]]
[[ -f "$TMP/sig.descendant.term" ]]
grep -q 'control: parent signal=15 -> terminate ffmpeg process-group' "$TMP/ffmpeg.real.log"
s="$($TMP/ffmpeg --mim-status)"
[[ "$s" == *'"activeJobs":[]'* ]]
[[ "$s" == *'"state":"stopped"'* ]]
[[ "$s" == *'"exitCode":0'* ]]
[[ "$s" == *'"lastTranscodeJob":{'* ]]

# Last-resort Linux parent-death protection: if the MIM itself is SIGKILLed and
# cannot run cleanup code, PR_SET_PDEATHSIG(SIGKILL) guarantees the direct
# ffmpeg.real process cannot survive indefinitely.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
echo $$ > "$MIM_TEST_DIR/pdeath.pid"
touch "$MIM_TEST_DIR/pdeath.ready"
while IFS= read -r line; do :; done
SH
chmod +x "$TMP/ffmpeg.real"
rm -f "$TMP/pdeath.pid" "$TMP/pdeath.ready"
rm -f "$TMP/control2.fifo"
mkfifo "$TMP/control2.fifo"
exec 8<>"$TMP/control2.fifo"
MIM_TEST_DIR="$TMP" "$TMP/ffmpeg" -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - <"$TMP/control2.fifo" >/dev/null 2>&1 &
mim_pid=$!
for _ in {1..60}; do [[ -f "$TMP/pdeath.ready" && -f "$TMP/pdeath.pid" ]] && break; sleep .05; done
[[ -f "$TMP/pdeath.pid" ]]
ff_pid="$(cat "$TMP/pdeath.pid")"
kill -0 "$ff_pid" 2>/dev/null
kill -KILL "$mim_pid"
set +e
wait "$mim_pid" 2>/dev/null
pdeath_rc=$?
set -e
exec 8>&-
[[ "$pdeath_rc" -eq 137 ]]
for _ in {1..60}; do
  if ! kill -0 "$ff_pid" 2>/dev/null; then break; fi
  sleep .05
done
! kill -0 "$ff_pid" 2>/dev/null
grep -q 'safety: parent-death SIGKILL configured for ffmpeg child' "$TMP/ffmpeg.real.log"

# An abnormal realtime FFmpeg exit is contained as clean EOF/no-video instead
# of returning a failed transcoder process status to SageTV.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
printf 'Error during encoding: device failed (-17)\n' >&2
exit 42
SH
chmod +x "$TMP/ffmpeg.real"
set +e
{ sleep .2; } | "$TMP/ffmpeg" -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - >/dev/null 2>&1
fail_rc=$?
set -e
[[ "$fail_rc" -eq 0 ]]
grep -q 'contained ffmpeg failure rc=42 -> MIM exit rc=0' "$TMP/ffmpeg.real.log" || {
  echo "ERROR: abnormal child exit was not logged as contained" >&2
  tail -80 "$TMP/ffmpeg.real.log" >&2
  exit 1
}

# A hardware encoder can pass the one-frame preflight and still fail under a
# sustained real workload. The failed backend is temporarily quarantined, and
# the next mapped job must select the software fallback instead of retrying the
# same broken hardware path.
grep -q 'quarantined failed hardware backend=qsv encoder=h264_qsv rc=42' "$TMP/ffmpeg.real.log"
d="$($TMP/ffmpeg --mim-dry-run -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts -)"
grep -q '^backend=software$' <<<"$d"
grep -q 'hardware runtime quarantine HIT backend=qsv encoder=h264_qsv' "$TMP/ffmpeg.real.log"

# Closing FFmpeg stdin before a forwarded runtime-control command must not kill
# the MIM with SIGPIPE. The broken control pipe is logged and contained.
cat > "$TMP/ffmpeg.real" <<'SH'
#!/usr/bin/env bash
if [[ " $* " == *" -encoders "* ]]; then printf ' V....D h264_qsv\n V..... libx264\n'; exit 0; fi
exec 0<&-
sleep 1
exit 0
SH
chmod +x "$TMP/ffmpeg.real"
set +e
{ sleep .1; printf 'videorateadapt -500\n'; } | "$TMP/ffmpeg" -stdinctrl -i "$TMP/media/test.ts" -vcodec mpeg4 -b 4M -f mpegts - >/dev/null 2>&1
pipe_rc=$?
set -e
[[ "$pipe_rc" -eq 0 ]]
grep -q 'containing EPIPE' "$TMP/ffmpeg.real.log"

echo "[PASS] MIM mapping + MiniPlayer switch teardown + crash-containment tests"
python3 "$ROOT/code/mim/tests/run_qsv_caption_queue_tests.py" --wrapper "$MIM" \
  --report "$ROOT/../../workspace/opensagetv-vibe-ffmpeg-mim/output/test-results/qsv-caption-queue.json"
python3 "$ROOT/code/mim/tests/run_stdin_eof_tests.py"
python3 "$ROOT/code/mim/tests/run_raw_duplex_tests.py"
