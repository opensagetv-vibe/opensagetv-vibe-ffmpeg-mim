# Persistent seek experiment (MIM-SEEK-001)

## Keyframe and full-GPU follow-ups (MIM-SEEK-003/004)

These remain external qualification tools, not an installed playback route.
Build with `MIM_EXPERIMENT_TASK=MIM-SEEK-004` and
`bash code/mim/experiments/build_persistent_worker.sh` from `/project` in the
unified dev container. The shared pinned002 library tree now includes QSV
decode/VPP; the original002 static worker is preserved for comparisons. No
qualified engine output or server package is replaced. `--test-captions` builds
and runs the separate bounded timestamp/caption queue unit test.

Worker CLI is `SOURCE h264_qsv AUDIO_INDEX BITRATE auto --keyframes --gpu`.
Without flags its original CPU/3s-preroll behavior remains. `--keyframes`
retains bounded compressed packets from the latest eligible MPEG2 keyframe
with a sequence header, including selected audio overlap. Scan limits are2s,
32768 scanned packets,2048 retained packets/16MiB. Missing safe evidence falls
back to the original seek before exposing an epoch, never replaying delivered
bytes. A first presented landing more than150ms late fails closed. Regular
unchanged sources only; this is not growing/live-file or all-codec support.

Explicit `--gpu` currently requires MPEG2 input/h264_qsv and real QSV surfaces
through mpeg2_qsv -> vpp_qsv advanced deinterlace -> h264_qsv, with no CPU video
decode/download/upload fallback. AAC remains software. Initialize source/sink
hardware parameters before filter init. Supply the actual source frame rate:
unknown input otherwise lets QSV assume25fps. VPP uses frame-rate timestamp
ticks; original GA94/A53 packet PTS are matched using that exact rational
rescaling, with duplicate/ambiguous matches refused, not a one-frame tolerance.
Packets, tuple bytes and PTS queue are bounded; each epoch discards old state.
The output cadence and exact source EOF frame count are independently checked.
`verify_persistent_caption_payload.py` parses original MPEG2 GA94 and output H264
registered T35 SEI, comparing every tuple byte at the rational presentation tick;
its small parser regression covers escaping, missing/duplicate and malformed
payload refusal. Presence/count-only checks do not replace this payload oracle.

`run_stock232_stream_worker.py --binary <004-worker> --keyframes --gpu
--backpressure --natural-eof --output <fresh004-dir>` runs real hardware under
stock/idle guards and exact temporary-executable custody. Unknown process
inspection preserves scratch and fails cleanup, never counts UNKNOWN as gone.
Use `--fixture-file <owned003-or004-ts> --targets 0,8,3` for the authored
field-motion/selected-tone fixture, `--deinterlace off` for its control, and
`compare_persistent_gpu_quality.py` for decoded-luma comparison to CPU bwdif.
`run_stock232_concurrent_workers.py` explicitly qualifies two independently
uploaded sources/PIDs with proven overlapping QSV lifetimes. This is deliberate
concurrency qualification under one guard, not uncontrolled playback actors.

For consumer compatibility, generate longer epochs with `--targets 12,24
--frame-limit 900`; Android's `scripts/mcp_persistent_gpu_output_test.py`
stages exact new owned test files through its commissioned SSH environment,
scans with the stock public MCP API, and tests ordinary Pull/Hardware on the
Non-Pro. It restores settings/captions/power and removes only hash-verified
test copies. These are independent30s files: their authored content/caption
origin remains12/24s, while their new file timeline begins at zero. Their decode
and ordinary seeks do NOT establish persistent producer-transition latency.

Local `test_persistent_stream_worker.py --keyframes --interlaced --gop 60`
exercises selected audio, backpressure, changed/malformed input, parent loss,
concurrency and EOF. `test_persistent_deinterlace.py --keyframes` independently
compares all forward/backward0/8/3 landings, not only the final output.
`--gop 120` exercises a GOP longer than the historical3s preroll. Remote
`--rounds 3` repeats12requests per selected audio (24total) with independent
decode/spectral/clock checks; it does not silently retry a failed epoch.
Keep the production decision below: runtime policy, negotiated plugin custody
and actual persistent-session transitions still need separate implementation
and qualification. Never orphan a stock-owned FFmpeg child to retain an encoder.

## MIM-SEEK-002 follow-up (external qualification complete, production NO_GO)

`build_persistent_libraries.sh` uses the pinned cached9.0.1 source and captured
Linux cross-toolchain/dependencies, out-of-tree in the owning active002 folder.
It never overwrites the qualified engine outputs. Use explicit `--resume` only
after inspecting a failed configure/build; do not create another staging copy.
`build_persistent_worker.sh` compiles `persistent_stream_worker.c` against those
libraries, not distro libav8. The worker is NOT installed or advertised.

The worker's stdin commands are monotonically owned seek requests; stdout is
JSON, each output epoch uses a new loopback TCP socket with fresh TS headers/
keyframe and old delayed-packet discard. Video decoder/encoder remain open;
selected audio is encoded to exactly one AAC track with a fresh cheap audio
epoch. It software-decodes source video and uses CPU bwdif in `auto` mode;
`off` bypasses that filter. Do not claim full hardware decode/VPP. Bounded
nonblocking output observes command,
EOF and termination under backpressure. `--sink` is private external SSH test
tooling only, not a public listener or server installation.

`test_persistent_stream_worker.py` creates a small caption/two-tone fixture,
checks two source audio selections, independent TCP epoch decoding/CEA/timing,
old blocked-output cancellation and hostile/changed-input/lifetime cases.
`test_persistent_deinterlace.py` authors actual moving interlaced fields and
compares decoded pixels against a pinned FFmpeg bwdif reference using the SAME
container timestamp origin. Its original unaligned reference was wrong; do not
replace the clock-aware oracle with flag-only checks or ordinary rebased trim.
`run_stock232_stream_worker.py` uses independent idle/stock20 guards and exact
temporary scratch only for real QSV qualification. Observed PID/executable
custody is checked before scratch removal, including failure cleanup. No tuner,
package installation or restart. QSV natural EOF drains/releases the encoder;
it does not advertise resume after NULL drain. Active seeks retain the context.

The002 selected AAC/TCP/A53/clock/backpressure/cancellation/concurrency/source
refusal, CPU field-motion oracle and real QSV encode tests pass externally.
Readiness is **NO_GO**, not production integration: filtered warm output takes
1.04-1.31s before socket bytes, versus roughly0.7-0.9s displayed production GPU
seeks (different witnesses, not a controlled speedup ratio). Full GPU decode/
VPP, profile/runtime adaptation, plugin custody and actual persistent-consumer
transitions were absent/unqualified at002. Follow-ups003/004 above qualify GPU
components but not production custody/profile/transitions. The existing GPU/restart route stays
unchanged. No capability/default/install change. Exact compact evidence and
source/build SHA: `artifacts/results/MIM-SEEK-002/RESULT.md`.

Reproduce in the unified container from `/project`, writing fresh test outputs
under `artifacts/active/MIM-SEEK-002/`. Build libraries, build the worker, then
run `test_persistent_stream_worker.py --binary <worker> --output <fresh-dir>`,
`test_persistent_deinterlace.py` with the same arguments, and (only on separately
verified idle stock232) `run_stock232_stream_worker.py --output <fresh-dir>`.
Preserve the current pinned library tree/worker as build inputs; old raw runs
are retired recoverably after compacting, not required by retained results.
Keep001's distinct older-library limits below intact.

This is external development tooling, not a plugin-installed engine or an
advertised production capability. Keep the pinned FFmpeg9 engines unchanged.
Use the existing unified development container; the probe needs its matching
distro libavcodec/libavformat/libavutil/libswscale development packages and C
compiler. The initial experiment uses distro FFmpeg8 libraries, not the pinned
production engine. Do not mistake its timings for Android/Web playback latency.

Compile `persistent_seek_probe.c` with `cc -O2 -Wall -Wextra -Werror` and
`pkg-config --cflags --libs libavformat libavcodec libavutil libswscale`, writing
the executable to `artifacts/active/MIM-SEEK-001/`. Run
`run_persistent_seek_probe.py --binary <probe> --fixture <stable-TS> --output
<fresh-active-directory>`. Both libx264 and h264_qsv are supported experiments.

`run_stock232_persistent_seek.py --bundle-libraries --output <fresh-directory>`
uses existing commissioned trust/SSH and MCP idle proof. It transfers a private
scratch-only library closure, executes QSV against the canonical caption90
fixture, downloads the outputs and removes only its exact mktemp scratch.
Nothing is installed, no SageTV restart, tuner or user setting is involved.
Never add those libraries to the server's global search path or plugin packages.

One decoder and encoder context stay open. Each command seeks the stable file,
flushes the decoder, decodes bounded3s preroll, drops earlier source frames and
forces a new keyframe. A continuous internal encoder clock identifies/discards
old delayed packets. Each result is a NEW independently decodable TS mux epoch;
selected audio is copied and A53 frame side data is preserved. `firstPacketMs`
measures first encoded-packet mux submission, not usable socket bytes or display.
Compare warm seeks with new instances using the SAME probe/options/library.

Initial direct binary TS seeking could land half a second late; the strict
source-time oracle rejected it. Bounded preroll corrects the measured fixtures.
This is not a general index, growing-file implementation or all-format guarantee.

## Production decision

Do not advertise this as persistent Transcoded Push. Stock SageTV explicitly
destroys/recreates its FFMPEGTranscoder process on time seek. Its child must obey
teardown; secretly orphaning an encoder is not compatibility. A plugin-owned
session would additionally need the pinned-engine/toolchain contract, actual
continuous mux/epoch signalling and backpressure, selected audio encoding,
captions including their presentation clock, cancellation/concurrency and
Android/Web consumer qualification. Those requirements are not supplied by
this finite copied-audio experiment. No silent route/default change is justified.

The bounded useful production candidate is separately negotiated obsolete-Push
shutdown (MIM-PUSH-STOP-001), not this probe. Keep its physical results separate.
