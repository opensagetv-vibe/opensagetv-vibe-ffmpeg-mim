# Common project workflow

## Current local storage

Run this project's `python workspace.py` from any directory to recreate
`../../workspace/opensagetv-vibe-ffmpeg-mim/tmp`, `output` and `persistent`.
Build/test/run entrypoints use these external folders; source stays here.
`tmp` holds caches/staging/active captures; `output` holds packages, fixtures
and compact results; `persistent` holds local settings, credentials and keys.
Do not delete the whole workspace without backing up persistent data and
private email. Missing folders are recreated; missing unique contents are not.
Retire obsolete owned data to `workspace/_deleteme/opensagetv-vibe-ffmpeg-mim/` with its
original relative path. Never empty it automatically. Emails belong only in
`workspace/_EMAIL/` and never in Git/packages. Older artifact paths below are
historical; see `workspace/shared/output/STOCK-CLEANUP-001/LAYOUT_MOVES.jsonl`
for the hash-verified relocation map. Shared scripts now live in
`projects/shared/scripts/`, but this project's initializer is self-contained.

## Task evidence lifecycle (current workspace layout)

Use this project's `python workspace.py` before writing task data. Active raw
captures, logs and staging belong in `../../workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/<task-ID>/`;
compact results belong in `../../workspace/opensagetv-vibe-ffmpeg-mim/output/results/<task-ID>/`.
The root `../../artifacts/` path and project-local `artifacts/` capture roots
are legacy paths, not destinations for new output. Update old tool arguments
before running them; do not recreate those folders.

At task closure, preserve the compact result and any unresolved failure or
canonical input. Preview `python -B ../shared/scripts/workspace-artifacts.py
retire --project opensagetv-vibe-ffmpeg-mim --task TASK-001 --reason "completed and reviewed"`,
then rerun with `--execute` in the same session after checking the exact
source/destination. This moves redundant raw data to
`../../workspace/_deleteme/opensagetv-vibe-ffmpeg-mim/tmp/active/<task-ID>/` with a verified
receipt; it never permanently deletes it. If evidence is mixed, first isolate
only the reviewed redundant files and use the exact-path retirement tool.
Run `python -B ../shared/scripts/workspace-artifacts.py audit` after the test
session to catch old roots and result-backed raw folders that still need review.
A result is a review candidate, not automatic proof that all raw data is safe
to retire. The canonical cleanup report is
`../../workspace/shared/output/CLEANUP_REPORT.md`.


Growing MPEG-TS seeks need source-content proof, not only advancing decoder
or server clocks. FFmpeg file follow=1 can hide AVSEEK_SIZE and silently ignore
input-side -ss while returning success. Qualify the bounded keyframe byte-window
and matching media/caption output trim against independent no-follow decoded
source frames. Preserve zero/completed paths and explicit invalid-probe refusal;
never infer an exact timestamp from bitrate-to-byte estimates. New wrapper
builds do not inherit untested Windows physical growing-file qualification.

Independent source-frame checks must preserve the production stream selection
and its A/V timestamp origin. Disabling audio can make FFmpeg rebase video to
its first PTS; a real OTA file can begin audio and video at different timestamps.
Use `code/mim/tests/windows_active_source_frames.ps1` for the Windows A/V
comparison: retain source audio in both decodes, compare only video hashes,
and report exact versus within-one-frame results separately. A video-only
oracle mismatch is not proof of an A/V playback defect.

Wrapper-only rebuilds must use the canonical target cross-compiler, not host
g++. The runtime packager checks x86-64 ELF identity and GLIBC<=2.28 before
replacing a Linux archive. Check the actual version requirements and preserve
the prior live build's provenance; after a same-source compiler correction,
run canonical protocol/argument tests, installed output and focused affected
consumer gates rather than relabeling old binary evidence as the replacement.
`code/tools/rebuild_mim_only.sh` initializes the external workspace and uses
both canonical Linux/Windows target compilers. Do not recreate project/output
or package while an archive's `.tmp` exists; independently match its wrapper
bytes to the current target before staging a local manager catalog.

MIM-AMD-WIN-002: AMF runtime qualification requires exact native target/peak
Get/SetProperty readback, produced progress, unchanged encoder identity and
independent packet high/low/recovery measurement. AVCodecContext mutation is
not hardware proof. Keep explicit engine capability, fixed VBV, no B-frames,
forced IDR, bounds/cooldown and old-engine refusal. D3D11 compatible scaling
needs explicit NV12 and single shader-readable render-target textures; default
array/encoder binding remains unchanged. AMF filter Init requires the surface's
software pixel layout, not the D3D11 handle type. Compare actual decoded pixels
with the same-decoder CPU resize reference, not just a successful process exit.
Keep independent Software-vs-hardware decoder/chroma results separate. Match
fixture frame clocks and declare colour metadata; do not lower a pixel threshold
to pass the optional AMF VideoConverter. These are scaling fixes, not GPU
deinterlacing or bit-exact MPEG2 decoder certification.

MIM-AMD-WSL-002: Windows AMF properties do not implement Mesa D3D12 VAAPI
control. Test explicit native VAAPI CBR parameter submission externally before
advertising any provider capability. Keep installed engines/Core/INI unchanged
during experiments and retain stream switching if native output does not react.
Never infer a native Linux/Unraid regression or GPU limitation from a WSL-only
result. Source patch/default-off tests are not physical encoder qualification.
The actual RX5500/Mesa26.2.4 experiment now proves native rate submission;
capability remains restricted to that live driver profile and a matching engine.
Reuse positive GPU profile proof rather than creating a device at every seek;
key it by engine/INI/boot/device/driver/environment identity and invalidate
after runtime failure. Settings changes must not inherit stale hardware proof.
Keep high/low/recovery packet and same-process/clock/decode gates independent
of a native submission log. Provider cold capability failure must not permanently
latch Direct/HLS unavailable after a later successful metadata probe; explicit
Off and closed service remain off. On Windows, send Bash test scripts through
binary LF stdin (or the installed unified command), not PowerShell's CRLF text
pipeline or fragile nested native-command quoting.
On a Push seek parser failure, inspect whether the replacement encoder ever
started. A wrapper exit78 before child creation is not a decoder/GPU failure.
Valid source/owner-qualified restart memory dated after the current wall clock
is stale: use min(startup seed, remembered safe rate), never a higher rate or
an invented media clock. Malformed/symlink/foreign policy remains refused.

MIM-AMD-WSL-001: for software-decode VAAPI resize crashes, retain actual old
argv/stderr and compare requested geometry with final filter placement. WSL
H264 defaults must scale before upload; native Linux/full-GPU/custom templates
must remain byte-equivalent. Query/encode listing is not VPP capability proof.
Compare source and unchanged no-scale controls before asserting embedded A53
support: this RX5500 WSL driver drops embedded captions in both old and new
outputs, while production uses the original-video side channel. Require actual
resized client caption continuity after the normal-manager update; never lower
that consumer gate merely because a standalone embedded-caption oracle was wrong.

MIM-NVENC-003 external qualification: `code/mim/tests/run_nvenc_extended.py
--case growing` and `--case load` run only on the commissioned idle225 host.
The former feeds the installed MIM a genuinely growing temporary file; the
latter creates exactly four owned720p60 workers. Require actual byte growth,
same real encoder PID/startTicks at both changes, packet bitrate, timestamps
and full output decode. Bound GPU/CPU/RSS sampling; never exhaust/reset the GPU
to test admission. The provider's opaque lease limit is tested separately.
HEVC feasibility uses run_hardware_rateadapt.py --server ubuntu_gpu --encoder
hevc_nvenc --task MIM-NVENC-003 with explicit task output: it does not enable
an unqualified production codec/control route. Browser/Android gates remain
separate actual consumers; generated growing input is not a borrowed tuner or
broadcast-live certification. Archive owned remote scratch before removing it;
after correction/closure retain compact results and retire raw local staging.

MIM-NVENC-002: use run_hardware_rateadapt.py --server ubuntu_gpu --encoder
h264_nvenc with an explicit artifacts/active/MIM-NVENC-002 output directory.
Require actual high/low/recovery packets, clean decode, clocks and identical
encoder PID/start ticks; an AVCodecContext log is not output evidence. Then
run native argv/mailbox negatives and the installed settings diagnostic before
Non-Pro/Web consumer gates. Match average/max native NVENC receipts, reject
reconfigure errors and require subsequent progress. Keep QSV and unsupported
fallback, engines, INI and stock20 unchanged. Normal-manager verification after
restart may refresh the catalog read-only, never repeat an uncertain install.
This external high/low/recovery plus affected consumer row is mandatory for
every newly tested GPU/host/backend. A fixed-rate encode or a replacement
stream does not qualify active-encoder adjustment. Report unsupported hardware
truthfully and retain fallback rather than promoting an untested capability.

MIM-DEINT-001: run the exact CPU-frame deinterlace argv guards against the
fresh wrapper, then actual installed legacy -deinterlace output versus the
same authored field-ID source/explicit-YADIF reference. Encoding/counters alone
do not prove deinterlacing. Preserve Off/caller-filter/Copy/full-GPU boundaries,
all engine/default/live INI bytes and protected stock files. Installation uses
the real general MCP plugin manager with catalog checkpoint and independent
recording/client guards; only the owned runtime package is replaced.

MIM-PUSH-STOP-001: only a negotiated completed regular-file Linux Push profile
can request prompt destruction of obsolete isolated output after parent loss.
STOP/QUIT, ordinary callers, raw EOF, active/unknown input, Direct/DVD and file
conversions retain their graceful contract. Run the eight-case process test
(including descendant cleanup/unrelated preservation), full affected native
pipe/metadata tests and Non-Pro frame/CC/A-V/EOF gates. Do not claim that faster
teardown removes every startup delay. Bounded startup-phase logging observes
existing stderr headers; it never measures first stdout byte or changes pipes.

MIM-SEEK-001 external libav proof stays outside runtime packages. Keep engine
pins and distinguish finite new TS epochs/copied audio from a reusable live
socket with selected AAC encoding, timestamp/CC clocks and client ownership.

SETTINGS-005: `code/mim/tests/run_hardware_backend_tests.py` exercises owned-
encode scope, explicit pins, unchanged Auto/INI, unavailable platform/encoder,
copy/software conflicts and private-option removal. Its deterministic backend
stubs are not real GPU proof. Follow with owning provider real QSV/VAAPI output,
seek/quality and Android Direct/HLS consumer gates. Reuse existing backend
filter/encoder guards, caption fixes and qualified engine bytes; do not paste
browser-specific command lines into Android or infer identical transports.

FIXED-002: for retained-session Direct seek502, correlate the exact recording
and requested offset with encoder stderr before changing the Android player.
H.264 VAAPI extra-header ENOSPC/8192bits is not disk-exhaustion proof. Reproduce
the real source/offset with unchanged hardware/filter/cadence, then add only
ccrepack and independently decode/check caption side data. Keep this filter
scoped to caption-preserving H.264 VAAPI; do not disable captions, globally
quarantine a healthy GPU or make a successful original Pull mask failed encode.
Run code/mim/tests/run_vaapi_caption_repack_tests.py and affected native guards,
then normal-manager installation and actual reported-source consumer seeks.

## Current stock-only server boundary

After an OS crash, preserve the dump/events and establish its actual driver/
process/stack before blaming the GPU or client. Matching symbols are required;
a wrong-symbol bucket is not a diagnosis. Desktop mapped-drive visibility is
not LocalSystem service access. Verify exact recording/fixture readability in
the service scope and actual capture bytes increasing before consumer gates.
Restore only the already configured exact mapping through authorized OS work;
never guess share credentials or weaken firewall/SMB policy. Record any
one-shot helper removal and preserve stock hashes/settings. Shared OpenDCT
may retain a crash-stuck upload/encoder lock even after Windows restarts:
inspect its existing logs first; never restart a shared capture service without
fresh all-owner activity guards and explicit authority for that interruption.
Delete-on-close marker proof covers process termination, not guaranteed cleanup
after a kernel crash. Distinguish pre-boot dead markers from new-run ownership;
retire only proven task-owned remnants recoverably, never a live/foreign lease.

For Windows caption capacity failures, distinguish pending reservations from
orphaned active job markers. Record redacted slot PID/port/age and exact live
process ownership; do not increase the pool or delete a different owner's
claim from the Android client. The canonical windows_caption_lease_test.cpp
uses the actual claim implementation; WindowsCaptionLeaseProbe.java verifies
Java8 visibility/readability and forced-stop removal, with an unrelated file
preserved. Run against a task-owned scratch pool, never the live plugin pool.

Windows MIM-WIN-001: distinguish Java8 byte-pipe correctness/throughput from
SSH-channel behavior. Canonical WindowsPipeProbe.java/windows_pipe_child.cpp
exercise exact0/1/1024/1025/18432/131072-byte EOF and1MiB17-burst duplex under
the actual server JVM. Encoder preflight is not real-source proof: compare
automatic versus explicit D3D11 adapter with identical input/options before
attributing FrameType0 to captions/rate/clients. Run windows_qsv_device_test.cpp
scope guards and mapped/native consumer gates. Respect explicit caller devices;
never replace drivers/Core/engines or shared INI to hide a failed row.

`.232` now runs protected official stock9.2.17. Older non-stock/Core-change
exceptions below are superseded. This separate runtime is delivered by the
FFmpeg SageTV plugin manager, never by replacing stock FFmpeg or injecting
Core. Preserve existing INI settings and no-plugin stock playback.

## Task fix and server-boundary policy

Apply this policy to every task workflow, including dependency fixes across
Vibe repositories. Fix and test necessary plugins and update the test-server
plugin without asking again solely for repository-boundary approval.

Prefer client fixes, then the owning stock-compatible plugin. All commissioned
servers, including `.232`, preserve stock Sage.jar, bundled Core natives and
stock FFmpeg. Missing interfaces use supported plugin/container options or stay
documented unavailable; never patch Core as a production or testing fallback.

Stock `.175` installation changes are limited to plugin installation/update.
Do not modify its stock Sage.jar, stock FFmpeg, Core binaries, or server
installation/configuration files. Preserve user settings, recordings and
unrelated clients; reversible supported SageTV playback APIs remain allowed.

Stock `.232` restarts are authorized for task updates without asking
again; coordinate them with active test guards and preserve data/settings.
  Always ask the user before restarting stock `.175`, even when it appears idle,
  unless an explicit user-granted bounded restart window is active. Record
  its UTC expiry in the task/handoff, and check expiry and revocation before
  every restart. After expiry or revocation, ask again; stock files stay protected.

Update owning TASKS.md, linked dependencies and the workspace suggested order
as work changes; move completed checkoffs into the checklist change ledger.
Test only affected gates, preserve unrelated completed matrices, and do not
stop independent authorized work for a status question or a dependency-only
permission request. Unrelated work, publication, destructive actions and
interruption of recordings/other users still require their own authority.

Run `dev.cmd` or `./dev.sh` with `test`, `validate`, `build`, `install`, or
`all`. Build creates Linux and Windows outputs. Install means the non-Android
MIM lifecycle/media suite; it does not enable MIM in a server.

For wrapper-only fixes with already qualified engines, run
`bash code/tools/rebuild_mim_only.sh` inside the existing unified DEV container
at `/project`. It rebuilds both wrappers with the existing toolchains and
refuses missing engines or changed engine hashes. Follow with affected
EOF/duplex/control/media/package tests and the ordinary plugin-manager update;
this is not a server installer or a substitute for physical acceptance.

Static validation derives the wrapper version from release.properties; do not
pin it to a historical public version. Raw stdin HUP is drained until actual
read EOF with queued bytes preserved. Do not restore a premature literal HUP
close merely to satisfy an obsolete source check; keep the exact EOF/duplex
behavioral regressions alongside source checks.

The MIM mapping suite includes `run_qsv_caption_queue_tests.py` against its
freshly compiled wrapper. Match the removed legacy token `-async ` exactly;
do not reject the distinct supported `-async_depth` option by substring.
It also runs `run_mpegts_probe_tests.py` against that exact fresh wrapper:
known TS discovery floor, larger/auto budgets, no guessed FPS, unchanged Copy/
stdin/non-TS and INI hash. For a real short-probe failure, compare the same
engine/input/options with one discovery variable changed;90kHz TS timebase is
not90kFPS. Cache presence does not inject metadata into the encoder. Preserve
actual Source cadence (including supported field-rate deinterlacing), rather
than hiding discovery errors by forcing FPS, switching GPUs or editing INI.
`run_qsv_seek_probe.py` is an explicit bounded idle-stock232 installed-engine
diagnostic, not a routine release matrix: preserve same-command before/after
evidence and inspect actual exit/output/GPU/caption/clock results. A baseline
PASS cannot erase an intermittent crash. Decoder-side A/53 names differ by
FFmpeg version; validate the reported side-data spelling before claiming loss.
The Android production-menu gate's optional `--fallback off --native-qsv-check`
reuses public owned-clock/FLUSH seeking; validate its trace before EOF retires
custody. Use its scoped capture-ready marker and an absolute host capture
output path. Do not repeat completed HLS/Web/adaptive matrices for this scoped
ordinary-Fixed queue change.

Before native Windows hardware/client tests, establish a bounded, owned
keep-awake request without changing the user's power plan. An SSH child's
`active` JSON alone is not proof: reconnect independently and verify the exact
PID/start time, scheduled-task ownership, expiry and `powercfg /requests`.
Check expiry during the batch and release/unregister only that owned request
at session end. Idle sleep is not a transcoder crash or recording-idle proof;
recheck the independent stock MCP activity guard after recovery.

For deinterlacing quality, a static field-ID barcode is not a universal
combing oracle: adaptive filters may correctly preserve its one-pixel detail.
Use the authored moving diagonal edge in `tests/motion_edge_quality.py` with
progressive and woven-Off controls, fixed source geometry and distinct-frame
checks. Do not fit the expected answer or infer motion quality from an encoded
frame count. Native Windows185 qualification measured both Intel adapters,
including QSV encoded output followed by independent decoding; this does not
by itself qualify HDMI scanout cadence or lip sync. The portable oracle's
positive/negative/frozen/truncated tests run in `run_mim_tests.sh`.

Put changed-files ZIPs in `artifacts/downloads`, use `update.cmd`/`update.sh`,
and create handoff packages with `create_ai_handoff_zip.cmd`. The sibling build
environment's `WORKFLOW.md` defines package verification and resume behavior.

For MIM-DEINT-001's installed active-file branch, run
`code/mim/tests/run_installed_active_deinterlace.py` using the commissioned
native Windows Python with Paramiko. It checks independent225 recording/client
idle and absence of encoders, then uses the existing host Python plus ordinary
container commands. Do not assume the minimal runtime image includes Python
or install a debugging package into it. Only a uniquely created `/tmp` input
is appended/removed; stock files, canonical fixtures, live INI and tuners remain
untouched. Require actual activeFile/software-decode/NVENC, growing input,
decoded field IDs, finite completion and cleanup. The deliberately paced
feeder's first-output time is not a normal broadcast/client timing result.
