# OpenSageTV Vibe FFmpeg/MIM

Current 0.4.51 beta candidate: 0.4.48 replaces WSL's ephemeral device
inode cache key with stable GPU/driver identity; 0.4.49 retains the required
original-video caption tap while omitting duplicate in-band A/53 on completed
Direct WSL VAAPI output. On a measured-capable AMD WSL D3D12 VA-API adapter,
0.4.51 starts completed-file, non-adaptive Direct HLS at 1000 kbps and raises
the same encoder to the configured bitrate after the first completed segment.
This avoids the observed higher-rate cold-start assertion. The opt-out is
`stdinctrl.wsl_vaapi_warm_start=false`; other GPU/source/transport paths are
unchanged. Installed Non-Pro fixed/adaptive and Chromium/WebKit fixed-HLS
start/seek/EOF gates passed. This is not a published or universal hardware
claim; genuine live/growing and browser captions after seek remain separate.

Development 0.4.45–0.4.47 adds an explicit, bounded VA-API runtime-bitrate
qualification for any detected render device and driver. The synthetic
same-process 6/2/6 Mbps encode must produce the measured packet rates,
continuous PTS/DTS and a clean full decode before a driver-specific positive
proof is cached. Capability queries and playback never run the test; existing
known-good exact profiles retain their previous admission. The proof is
invalidated by engine, selected device, adapter environment or driver changes,
or a runtime output failure. An unchanged WSL reboot or a copied test INI
changing only logging/output does not erase the
physical encoder proof. On the
RX5500/WSL lab the installed plugin measured 6004/2017/2493 kbps for its
separate 6000/2000/2500 test in one process.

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

Development0.4.41 adds private Intel185 WSL VAAPI runtime-rate qualification
only for the exact nine-patch Mesa26.2.4 library SHA256 and tested UHD770/
ArcA750 identities. Required safe single-list/CQP-initialization/IDR flags
must be enabled; flag changes invalidate the positive proof cache. Other
drivers/cards and ordinary Linux/Unraid defaults remain unchanged. The
STOCK-019 external proof is complete; MIM-INTEL-WSL-001 owns the separate
installed provider/client acceptance and is not implied by this source note.

Development0.4.40 fixes real growing MPEG-TS input seeks that FFmpeg follow=1
could silently ignore. Existing FFprobe resolves a bounded aligned keyframe
byte window with matching primary/caption output trim; invalid probe data
refuses explicitly. Native225 source-frame/installed Non-Pro and browser gates
pass; both wrappers compile without changing the engines or stock SageTV.
Windows40 is compiled, not physically requalified. Exact native RX5500 scope
and explicit observations: artifacts/results/MIM-AMD-LINUX-001/RESULT.md.

Development0.4.39 fixes VAAPI's invalid64x64 availability probe: native RX5500
requires at least128x128;320x180 succeeds. It also adds the externally measured
native RX5500/radeonsi Mesa26.2.4/kernel7.0.0-44 profile behind the existing
default-off runtime-rate option, with selected PCI render-node and driver/INI/
boot/engine cache identity. Native6006->2018->5975kbps keeps the same encoder
PID/start, monotonic DTS and strict clean decode. Installed client acceptance
is scoped complete in MIM-AMD-LINUX-001; these results are not universal AMD/VAAPI,
an Unraid physical test or a reason to enable unqualified drivers by default.

Development0.4.38 adds default-off native H264 VAAPI CBR rate submission only
for the externally qualified RX5500/Mesa26.2.4 WSL D3D12 engine/profile.
External6→2→6Mbps packets, installed settings output and actual Non-Pro HLS/
Transcoded Push plus Chromium/WebKit HLS consumers prove same-encoder changes.
Software MPEG2 decode/filtering remains explicit; this is not universal VAAPI
or full-GPU support. Native Linux/Unraid defaults and Windows37 are unchanged.
Canonical portable wrapper3774d8d8 requires at most GLIBC2.25; package validation
rejects an incompatible ELF ABI. See MIM-AMD-WSL-002's result for exact builds,
failure classification, affected final-package scope and preserved limits.

Development0.4.37 adds an explicitly detected native Windows AMF rate-property
bridge. The provider requires `runtimeBitrateAmfRevision=1`; the engine's
`-sagetvamfratectrl` marker is probed by exact engine identity. H264 AMF uses
the qualified CBR/no-B-frame/forced-IDR profile and native target/peak receipt
plus produced video before ACK. Existing opt-ins/bounds/cooldowns remain.
RX5500 native external H264/HEVC, installed settings, eight affected Non-Pro
rows and both Chromium/WebKit consumers pass MIM-AMD-WIN-002. HEVC is
external proof only, not an advertised client in-place route. Windows QSV,
D3D12 rate control remained unqualified in37; the narrow WSL VAAPI38 result
above is separate. The explicit compatible
D3D11 scaler passes same-decoder pixel checks; optional AMF VideoConverter and
GPU deinterlacing do not. See artifacts/results/MIM-AMD-WIN-002/RESULT.md for
exact installed revisions, limitations and preservation. No stock Core replacement.

Development0.4.36 keeps default H264 VAAPI encode-only resizing on the CPU
before upload on WSL2/d3d12. GPU VPP crashed on RX5500 despite Software decode.
The hardware encoder, requested size, cadence and captions remain unchanged.
Native Linux/Unraid/full-GPU/other encoders, no-scale jobs and custom templates
retain their paths. MIM-AMD-WSL-001 owns installed output/consumer acceptance;
no hardware-filter or in-place-rate capability is implied.

Development0.4.35 restores native Windows AMF system-memory Auto/On
deinterlacing through existing software templates and maps its speed setting
to AMF's `-quality` option. Off/caller hardware surfaces/filters, Copy and
Linux remain unchanged. Actual RX5500 acceptance stays in MIM-AMD-WIN-001.

Development0.4.34 corrects native Windows AMF/D3D12 availability-probe geometry
on RX5500: 64x64 fails while an otherwise identical 320x180 encode succeeds.
Linux/Unraid probes and all engines remain unchanged. Actual consumer, filter
and runtime-rate qualification is separately tracked by MIM-AMD-WIN-001.

Development0.4.33 prevents Windows PID reuse from turning old status metadata
into a fictitious active MIM job. New records use exact process-creation ticks;
legacy records compare actual creation time with their recorded start. It does
not stop processes, delete unmatched records or change Linux status liveness.
See MIM-INTEL-WIN-001 for actual installed scope, not an all-GPU PASS.

Development0.4.31/32 adds narrowly scoped WSL2/d3d12 VAAPI compatibility:
valid320x180 encoder preflight, and one-reference H264 output only when B-frames
are zero and the caller did not specify references. Native Linux/Unraid and
explicit caller parameters stay unchanged. VAAPI generally supports MPEG2;
this RTX2060 WSL D3D12 driver exposes no MPEG2 decode profile, so its qualified
fallback uses Software decode/filter with GPU encode. Native NVDEC/NVENC is a
separate working full-video-GPU path. MIM-WSL-003 retains installed output and
consumer scope; neither API availability nor encode exit0 proves usable output.

Development0.4.30 reuses a claimed original-video caption tap for explicitly
enabled Linux local growing-file GPU decode. No claim or growing opt-in keeps
the legacy caption-safe Software decoder; native Windows is unchanged. Actual
stock226/Non-Pro NVDEC/NVENC, CC, seeks and HDMI pass under MIM-WSL-002. This
does not enable the separate Linux growing Push bitrate-control source gate.

Development0.4.29 recognizes Windows-hosted WSL2 GPU-P when selecting an
automatic Linux backend: Microsoft/WSL2 kernel plus character /dev/dxg permits
the actual NVENC encode preflight; VAAPI also requires a character DRM render
node. This is not hardware qualification or a substitute for the preflight.
Native Linux/Unraid vendor checks and explicit policy remain unchanged.
MIM-WSL-001 owns installed output, rates and both-client qualification.

Development0.4.28 preserves one validated owned Push request arriving during
the native cooldown instead of silently consuming it. Stale/invalid/duplicate
requests still retire without replay. MIM-WIN-003 reproduced the loss during
real growing broadcast playback; the new native regression fails on0.4.27.
Installed before/after and client acceptance remain required, not inferred here.

Development0.4.27 extends the qualified Windows H.264 NVENC stock-Push rate
bridge to growing files. Growing snapshots cannot inherit completed-file
restart memory; Linux's existing active-file exclusion is unchanged. Native
generated-growing control and startup-policy experiments pass on RTX2060;
actual consumers and broadcast-live acceptance belong to MIM-WIN-003. External
HEVC reconfiguration feasibility is not production HEVC adaptive negotiation.

Development0.4.26 adds optional Windows H.264 NVENC same-process bitrate control
and continuous stock Push, alongside the Linux capability introduced in0.4.25.
Windows requires its own native revision; Windows QSV remains unqualified.
The Windows child is job-contained, its generation liveness is kernel-owned,
and all native rate receipts still require continuing output. MIM-WIN-002
owns the external and installed-client qualification.

Development0.4.25 added optional Linux H.264 NVENC same-process bitrate control,
negotiated separately from hardware encode support. It reuses the existing
installed engine's videorateadapt hook and native NVENC reconfiguration; no
engine replacement, second encode or geometry change is needed. Native CBR
receipts and subsequent output are required, with errors/timeouts holding
control. Site/session opt-ins remain off by default. See MIM-NVENC-002 and
paired FFMPEG-NVENC-002 for exact RTX2060/consumer evidence and exclusions.

Development0.4.24 corrects missing deinterlacing on mapped software-decoded
NVENC/software output. Stock Core's legacy flag was consumed without a modern
filter. Existing INI software templates now apply unless Off or the caller
already supplies a filter. Full-GPU/Copy/native paths and engines are unchanged.
Installed qualification belongs to MIM-DEINT-001/STOCK-009, not this source note.

Current unreleased0.4.22 additionally qualifies cache-failure invalidation,
bounded Linux QSV low-rate output and conservative continuous-Push startup/seek
retention. See compact MIM-CACHE-001, MIM-QSV-002 and MIM-PUSH-START-001 results;
actual encoder output and Android/Web consumer evidence are separate. No
time-expiring positive native preflight, silent resolution/FPS reduction,
stock FFmpeg/Core replacement or all-vendor/Windows-runtime claim is implied.

Development TRANSPORT-005 reuses the original-video caption tap for continuous
Push GPU decode/filter/encode, including stock-owned seeks. Only negotiated
profiles may wait at most2s for a caption reservation; an actual listener claim
is required. Old/unsupported paths keep conservative behavior. Both wrappers
build with unchanged engines; three Non-Pro Linux GPU/caption/seek rows and
HLS control pass on unchanged stock232. See artifacts/results/TRANSPORT-005;
not Windows runtime/live/WAN/all-vendor qualification or publication.

Development TRANSPORT-003 adds exact-generation continuous Push QSV control,
separate from HLS. A validated optional public profile handle permits bounded
local rate requests; matching reset plus produced progress is required before
ACK. Stale/duplicate/ambiguous/alias requests fail closed. Stop retires only
known owned generation files, never unknown contents. Final Linuxc388c208 and
Windows4a54de89 wrappers build with unchanged engines; full native tests and
six affected Non-Pro/Linux rows pass. In-place qualification is Linux H.264 QSV
completed-file only, not Windows/live/raw-pipe/all-GPU. See owning compact result.

Development SETTINGS-005 exposes optional `hardwareBackendRevision=1` for an
owned Direct encode only. Private `-sagetvhardwarebackend` is validated and
removed before FFmpeg; its in-memory session choice never edits authoritative
INI. Explicit QSV/NVENC/VAAPI/AMF selections use the existing qualified backend
pipeline and refuse unsupported hardware without an unrequested fallback.
Auto and ordinary callers retain their existing selection. The shipped
Linux/Windows targets cannot execute macOS VideoToolbox; that named Web parity
choice refuses explicitly here. Engine pins/binaries remain unchanged.

Development0.4.20 adds a Windows OS-owned caption claim so terminating MIM
cannot leave its active slot file behind. The actual Java8 forced-stop probe
fails before and passes after the fix. It retains0.4.19's pipe/device changes
below; installed acceptance and remaining scope belong to MIM-WIN-001.

Development0.4.19 removes the Windows raw-stdin pump throttle and explicitly
initializes D3D11 for software-frame H.264 QSV(default adapter0, optional
`hardware.windows_qsv_device`). Caller-supplied devices/hardware input and
other platforms/codecs are unchanged. Real Windows185 comparisons, Java8 pipe
tests and installed consumer results are owned by MIM-WIN-001. This is not
universal Windows/QSV or in-place-bitrate certification; publication is held.

Development0.4.17 fixes the reproduced ordinary Fixed Linux H.264 QSV
caption-encode crash by limiting system-memory submissions to one frame in
flight. Captions and GPU encoding remain enabled; bitrate, VBV, filters and
cadence are unchanged. Installed through FFmpeg Plugin0.1.32 on stock232;
Non-Pro Media3/Legacy Exo pass sustained post-seek output, repeated seeks,
pause/resume and actual EOF. Both wrappers build against unchanged engines.
See `artifacts/results/MIM-QSV-001/RESULT.md` for the causal evidence and
limits; this is not universal driver, hardware-decode or Windows certification.

Development0.4.16 adds optional `runtimeBitrateControlRevision=1` for Linux
H.264 QSV file-input jobs. Both site and session opt-ins are required. Private
`-sagetvruntimebitrate` is consumed by MIM; it never leaks to ordinary FFmpeg
or enables raw-pipe/copy/unsupported encoders. Existing `videorateadapt` is
reused, not a second external command protocol. Native Web argv and legacy
Direct mapping both select the qualified CBR profile. Linux/Windows wrappers
are rebuilt; the four qualified engine binaries remain unchanged.
Actual stock232 synthetic settings diagnostic measures6.09→2.02→2.47Mbps in
one QSV process with clean60fps decode. See the owning FFmpeg Plugin contract;
consumer/network and unavailable-vendor scope remains separately recorded.

Development0.4.15 adds the optional `responsiveHlsRevision=1` contract for
FFmpeg Plugin0.1.28. Only an explicitly requested owned Direct segment/M3U8
transcode consumes `-sagetvresponsivehls` and applies forced IDR to the actual
H.264 QSV encoder. The flag is removed for other scopes and other encoders
never receive the QSV-only option. No FFmpeg/FFprobe engine, default INI or
ordinary Fixed behavior change. Both wrappers build; local CPU proof is not
physical Windows/GPU/device/WAN certification. Public0.4.11 is unchanged.

Modern FFmpeg and SageTV Media Interface Module add-on for Linux/amd64 and
Windows/amd64. The stock container installs this only through the separate
FFmpeg plugin, never by image seeding or replacing stock FFmpeg. Public0.4.11
remains unchanged;0.4.14 is the qualified raw-duplex development base for
the optional0.4.15 HLS change above.
Its bounded Linux pipe correction is qualified on actual stock232 WTTW fullGPU
growth/natural960s completion, plus affected one-picture/DVD/caption/control
rows. Exact original lost-file stall cause remains unproven. Physical Windows
and MIM-STDIN-001's separate legacy Fixed row remain explicitly pending.
The preceding0.4.13 MIM-STDIN-001 candidate
It fixes Linux raw-pipe EOF truncation, is installed through FFmpeg Plugin
0.1.25 on stock232, and retains the existing FFmpeg/probe engine bytes.
Six exact EOF count/hash cases and affected control/media/package tests pass;
broader physical qualification remains tracked in TASKS.md.

The current public add-on version is 0.4.11. It builds both targets in the unified
Ubuntu 26/OpenJDK 11 development container. The FFmpeg source baseline is
`n9.0.1`; SageTV's runtime `videorateadapt` control is applied as a narrowly
scoped patch.

The0.4.11 prerelease rebuilds only MIM for Linux/Windows. Its FFmpeg/FFprobe
engines are byte-identical to the qualified0.4.10 packages; the engine banner
therefore retains its0.4.10 build label. No new GPU/Windows physical matrix is
implied. Installing the paired FFmpeg Plugin0.1.5 provides the negotiated
owned-stream recovery used by Android0.5.101; older/missing support keeps
ordinary Fixed playback.

MIM also preserves SageTV's legacy FFmpeg command contracts. In particular,
current FFmpeg metadata output is adapted to the stream-index syntax expected
by stock SageTV, so imported MKV/AVI duration and stream discovery work without
repairing media files. When stock MiniPlayer subsequently requests its legacy
`-f dvd` compatibility stream without an explicit video codec, MIM remuxes the
existing compatible streams to MPEG-TS instead of passing copied H.264 to the
incompatible DVD muxer. This changes only the temporary network transport; it
does not rewrite the library file.

For optional transformed DVD playback, the sibling SageTV FFmpeg plugin owns
the Core extension provider and invokes MIM's existing `-sagetvdiscstream`
mode only after `--mim-capabilities` reports `dvdStreamTransform: true`.
SageTV Core knows only the generic `dvd_mpegts_v1` transport and has no
MIM/FFmpeg process dependency. If this runtime or capability is absent, the
updated Core safely retains native DVD playback.

```bash
./code/docker/run_unified_builder.sh all
```

That compatibility launcher delegates to the sibling
`opensagetv-vibe-build-env` wrapper. It never creates a component-specific
image or container.

The standard takeover/update entry points are documented in
[`WORKFLOW.md`](WORKFLOW.md) and work from any caller directory.

Outputs are written to `output/linux-x64` and `output/windows-x64`. Linux/Unraid release images consume only the Linux directory. Windows artifacts are retained as a separate release package.

This repository publishes source and commissioning/build scripts. It does not
publish a Docker image or push any container to a registry; the shared
`opensagetv-vibe-build-env` image may be exported to a file for offline
commissioning.

MIM is experimental and remains disabled by default in the SageTV runtime.
The non-Android gate passes: installer rollback, option/control forwarding,
crash containment, completed recordings, growing/join-in-progress MPEG-TS,
repeated start/stop, Intel VAAPI, and software fallback. Intel VAAPI is the
commissioned stable default; QSV remains behind VAAPI in Auto preference.
The reproduced caption-bearing system-memory H.264 crash is corrected in
development0.4.17; other QSV/driver scopes require their own qualification. Final
Android IJK repeated live switching and legacy-Exo software pause/play now
pass on the commissioned Intel host. Final promotion still requires the exact
release-artifact matrix plus physical AMD and NVIDIA tests.

Caption preservation never injects synthetic text into live television. The
wrapper carries a station's existing ATSC A/53 CEA-608/708 frame data through
FFmpeg with `-a53cc 1`. When preservation is enabled, input decode stays in
software so GPU decoders cannot discard that metadata; filtering/upload and
QSV/VAAPI/NVENC video encoding remain hardware accelerated. Synthetic caption
injection belongs only to the Android project's deterministic test generator.

Run only the complete non-Android MIM suite through the shared build container:

```bash
../opensagetv-vibe-build-env/opensagetv-vibe-dev.sh test-mim
```

The suite writes `output/test-results/non-android-suite.log` and returns
non-zero if any required check fails.

Query the wrapper itself while a Fixed job is running, or after it stops:

```bash
/opt/sagetv/server/ffmpeg --mim-status
```

The JSON response reports all live MIM jobs plus `lastJob` and
`lastTranscodeJob`. Tests must use the latter when a metadata probe ran near
the transcode. A hardware commissioning gate checks `backend`, `encoder`, and
`hardwareEncode`; CPU utilization is not accepted as evidence of GPU use.
The default status directory is `cache/status` beside the wrapper and can be
changed in the `[status]` INI section.
