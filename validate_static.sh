#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"

for f in "$ROOT"/*.sh "$ROOT"/code/docker/*.sh "$ROOT"/code/mim/tests/*.sh; do
  bash -n "$f"
done
python3 -m py_compile "$ROOT/code/tools/apply_videorateadapt.py"
if command -v g++ >/dev/null 2>&1; then
  g++ -std=c++17 -fsyntax-only "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
fi

test ! -e "$ROOT/build_opensagetv_vibe_builder_image.sh"
test ! -e "$ROOT/build_opensagetv_vibe_builder_image.bat"
test ! -e "$ROOT/cleanup_old_opensagetv_vibe_build_images.sh"
test ! -e "$ROOT/docker/Dockerfile"
test ! -e "$ROOT/code/docker/unified_entrypoint.sh"

grep -q 'opensagetv-vibe-build-env' "$ROOT/code/docker/run_unified_builder.sh"
grep -q 'opensagetv-vibe-dev.sh' "$ROOT/code/docker/run_unified_builder.sh"
grep -q 'ffmpeg-linux' "$ROOT/code/docker/run_unified_builder.sh"
grep -q 'ffmpeg-windows' "$ROOT/code/docker/run_unified_builder.sh"
grep -q '^FFMPEG_COMMIT=bf1b838f2ab88b4f8fd83443325c782ea0e0f7fa$' "$ROOT/settings.ini"
! grep -Eq 'SAGETV_BUILDER_(IMAGE|CONTAINER)|opensagetv-vibe-ffmpeg-mim-builder' \
  "$ROOT/settings.ini" "$ROOT/code/docker/run_unified_builder.sh"
grep -q 'SAGETV_FFMPEG_COMMIT' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'build_environment=' "$ROOT/code/docker/build_target_unified.sh"

# x86/Win32 must not be an active build target.
for f in \
  "$ROOT/settings.ini" \
  "$ROOT/code/docker/run_unified_builder.sh" \
  "$ROOT/code/docker/build_target_unified.sh" \
  "$ROOT/ffmpeg.real.ini"; do
  if grep -Eqi 'windows-x86|windows_x86|base-win32|targets/win32|btbn_win32|BUILD_WINDOWS_X86|BTBN_WIN32' "$f"; then
    echo "ERROR: stale x86/Win32 build reference in $f" >&2
    exit 1
  fi
done

! grep -q 'windows-x86' "$ROOT/docs/BUILD_MATRIX.md"
! grep -q 'output/windows-x86' "$ROOT/README.md"


# Deployment naming/init requirements.
grep -q 'MIM_NAME=ffmpeg_MIM' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'MIM_NAME=SageTVTranscoder.exe' "$ROOT/code/docker/build_target_unified.sh"
! grep -q 'MIM_NAME=ffmpeg_MIM.exe' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'ffmpeg_init.sh' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'chmod 777 -- "$exe"' "$ROOT/ffmpeg_init.sh"
bash -n "$ROOT/ffmpeg_init.sh"

grep -q 'cp "$PROJECT/ffmpeg_init.sh" "$OUT/ffmpeg_init.sh"' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'cp "$PROJECT/diagnose_miniplayer.sh" "$OUT/diagnose_miniplayer.sh"' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'cp "$PROJECT/diagnose_sagetv_abort.sh" "$OUT/diagnose_sagetv_abort.sh"' "$ROOT/code/docker/build_target_unified.sh"
grep -q 'MIM_NAME=SageTVTranscoder.exe' "$ROOT/code/docker/build_target_unified.sh"


# Runtime Docker checks belong to the separate sagetvopen-sagetv-server-java11-gpu project.
# This repository validates only FFmpeg/MIM source, configuration, and output.

# v0.4.10 keeps containment and restores stock FormatParser stream syntax.
mim_version="$(sed -n 's/^VERSION=//p' "$ROOT/release.properties" | tr -d '\r')"
[[ "$mim_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
grep -Fq "MIM_VERSION = \"$mim_version\";" "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q -- '--mim-capabilities' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q -- '-sagetvdiscstream' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'qsv:hw,child_device=' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'hardware_encode_preflight' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q '^preflight_hardware_encode=true$' "$ROOT/ffmpeg.real.ini"
grep -q 'probe-cache BYPASS active probe_bytes=' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'yadif_cuda=deint=interlaced' "$ROOT/ffmpeg.real.ini"
grep -q 'format=nv12,hwupload' "$ROOT/ffmpeg.real.ini"
grep -q 'preserve_sagetv_output_contract' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q '^preserve_sagetv_output_contract=true$' "$ROOT/ffmpeg.real.ini"
grep -q 'const bool hardware_decode=' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q '^caption_software_decode=true$' "$ROOT/ffmpeg.real.ini"
grep -q 'force_caption_software_decode' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'captionSideChannel' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'original-video GA94 records' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'original-video A/53 side-channel gate' "$ROOT/code/mim/tests/run_media_tests.sh"
grep -q '^\[caption_side_channel\]$' "$ROOT/ffmpeg.real.ini"
grep -q '^pool_directory=caption-pool$' "$ROOT/ffmpeg.real.ini"
sed -n '/^\[caption_side_channel\]$/,/^\[/p' "$ROOT/ffmpeg.real.ini" | grep -q '^enabled=false$'
grep -q 'claim_caption_side_channel' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'caption-side-channel: released loopback port=' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"

grep -q '^isolate_child_process=true$' "$ROOT/ffmpeg.real.ini"
grep -q '^terminate_grace_ms=2000$' "$ROOT/ffmpeg.real.ini"
grep -q '^clean_exit_on_ffmpeg_failure=true$' "$ROOT/ffmpeg.real.ini"
grep -q 'setpgid(0,0)' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'kill(-pid,sig)' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'containing EPIPE' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'contained ffmpeg failure' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'PR_SET_PDEATHSIG,SIGKILL' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'handle_parent_stdin_closed("stdin EOF")' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
# HUP must be drained through read()==0, not prematurely treated as EOF;
# the old literal-HUP call was removed by the qualified raw-pipe fix.
grep -Fq 'if(re&(POLLIN|POLLHUP))' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -Fq 'ssize_t n=read(STDIN_FILENO,tmp,sizeof(tmp))' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -Fq 'raw_pending.empty()' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'control: parent signal=' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"

grep -q 'has_flag(a,"-dumpmetadata")' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'compat: SageTV -dumpmetadata' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'legacy_sagetv_metadata_line' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'compat: removed obsolete SageTV thumbnail frame-selection options' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'compat: translated legacy -vsync to -fps_mode' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'compat: translated legacy thumbnail -deinterlace to yadif' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'compat: translated legacy SageTV thumbnail crop order' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'ffmpeg_transcode_loglevel=error' "$ROOT/ffmpeg.real.ini"
grep -q 'ffmpeg-stderr:' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q '^file=./ffmpeg.real.log$' "$ROOT/ffmpeg.real.ini"
grep -q 'log_name="./ffmpeg.real.log"' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q 'remove_opt_value(a,{"-vsync","-fps_mode"})' "$ROOT/code/mim/sagetv_ffmpeg_mim.cpp"
grep -q "does not contain the SageTV -sagetvratectrl patch marker" "$ROOT/code/docker/build_target_unified.sh"
grep -q '"\$cxx_command" "\${MIM_FLAGS\[@\]}"' "$ROOT/code/docker/build_target_unified.sh"
! grep -q '"\${cxx_args\[@\]}" "\${MIM_FLAGS\[@\]}"' "$ROOT/code/docker/build_target_unified.sh"

echo "[PASS] v$mim_version FFmpeg/MIM static validation"
