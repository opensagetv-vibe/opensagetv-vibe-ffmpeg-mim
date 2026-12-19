# Changelog

## 0.4.51 beta candidate — RX5500 WSL VAAPI cold-start correction (2026-12-19)

- On qualified AMD WSL D3D12 VA-API completed-file Direct HLS, avoid the
  observed cold-start assertion at 1250-2500 kbps by starting the same encoder
  at 1000 kbps and requesting the configured rate in place after its first
  completed segment. This is default-on for that exact path and can be opted
  out with `stdinctrl.wsl_vaapi_warm_start=false`; adaptive client control,
  live/growing input, other GPUs and stock FFmpeg are unchanged.
- The installed private plugin passed Non-Pro fixed/adaptive A/V, seeks and
  EOF, plus Chromium/WebKit fixed HLS start/seek/EOF. Packet measurements
  confirm a stable 2500 kbps-range output after warm-up; separate same-process
  2500/4000/8000 kbps trials decoded cleanly. This is not a broad AMD driver
  or live-source qualification.

## 0.4.49 private WSL VAAPI Direct caption-tap candidate (2026-12-17)

- Keep the original-video caption side channel mandatory for completed Direct
  HLS; omit duplicate A/53 into the H.264 VAAPI encoder on that path only.
  The same Android source previously ended at a Mesa assertion before media.
  Affected physical startup/rate/seek/EOF gates are required before release.

## 0.4.48 private WSL measured-proof cache correction (2026-12-17)

- Key measured VAAPI rate proof by stable device numbers, selected GPU,
  driver/engine identity instead of WSL-recreated inode timestamps. Installed
  RX5500 proof survived an actual WSL stop/start; high/low/recovery packet
  bitrates and clean decode passed. A changed driver or runtime failure still
  invalidates the proof. This corrects the 0.4.47 restart claim below.

## 0.4.47 private RX5500 VA-API rate follow-up (2026-12-17; not published)

- Add an administrator-invoked, bounded hardware test that admits a selected
  VA-API encoder only after measuring one process at high/low/recovery packet
  bitrates with continuous timestamps and clean decode. Ordinary playback and
  capability queries never run this test.
- Cache the measured result by engine, selected GPU, driver and relevant rate
  environment rather than the INI copy or WSL boot ID. Hardware/driver changes
  and failed runtime output still invalidate it. No card or host address is
  hardcoded.
- Installed stock `.185` RX5500 plugin test passes 6004/2017/2493 kbps for
  6000/2000/2500 requests, and Chromium/WebKit HLS pass two in-place steps
  with decoded playback, seek and EOF. Other clients and live/growing sources retain
  their own qualification gates. Stock Core, bundled FFmpeg and engines are
  unchanged.

## 0.4.43 private WSL D3D12 follow-up (2026-12-15; not published)

- Scope the completed-file HLS EOF guard by detected WSL D3D12 VA-API
  environment rather than one host address, adapter name or driver digest.
  Preserve the existing INI opt-out key and finite video/caption bounds.
- Installed stock Docker `.185` on pinned patched Mesa26.2.4 passes UHD770
  MPEG-2 GPU decode, VAAPI deinterlace/scale/encode, Non-Pro/Chromium/WebKit
  captions, seeks and EOF. ArcA750 passes isolated full-chain EOF; other
  drivers and client-facing in-place bitrate remain unqualified.

## 0.4.41 local Intel185 follow-up (2026-12-14; not published)

- Exact corrected Mesa profile and driver-byte cache identity; deny both failed
  candidates before cache lookup. Scoped software-frame/native-rate policy
  preserves original-video caption copying and explicit caller refusals.
- Preserve Web and explicit owned Direct/HLS child error status; keep stock
  MiniPlayer containment. Twelve finite child cases and both wrappers/ABI pass.
- Installed Web acceptance is limited to the recorded ordinary HLS/software-
  decode profile. Both Non-Pro90s HLS rows pass; corrected-UHD60s EOF139,
  original intermittent and optional full-hardware limits remain open.


- Reject seven failed experimental Mesa driver hashes before positive runtime
  cache lookup; newer upstream trials remain unqualified after ordinary EOF/
  Web seek139. Scoped Non-Pro passes are retained with exact driver/version.

## 0.4.40 beta release preparation (2026-12-09)

- Consolidate qualified continuous Push, source-audio selection, conservative
  startup/rate control and source-owned growing-file seeks since0.4.20.
- Preserve exact engine binaries and stock SageTV. Native wrapper/contracts and
  inspected deterministic Linux/Windows runtime archives pass PUBLISH-002.
- Platform-specific hardware/filter/rate results retain their recorded limits;
  held experimental Mesa changes are not bundled or advertised as qualified.

## 0.4.40 development — real growing MPEG-TS seeks

- Returned RTX2060 Windows172 native-first and WSL113 affected MIM40 gates
  now pass, including independent A/V-clock source frames, matching caption
  preroll/new growing A/V and measured same-PID high/low/recovery output.
  Exact backend limits remain in MIM-WIN-004/STOCK-015; engines/Core unchanged.

- Fix `follow=1` hiding file size and causing input-side seeks to silently
  replay the beginning. Resolve a bounded keyframe byte window with the
  existing FFprobe, then trim at most eight seconds on both media and caption
  outputs. Short seeks use bounded output trim; zero/completed inputs retain
  their existing paths. Invalid/missing probe data fails explicitly.
- No SageTV Core or FFmpeg engine patch. Both wrappers compile; all four
  qualified engine files remain byte-identical. Linux source-frame matches at
  120/480 seconds are within one frame of an independent accurate-seek window.
  Native225 and later returned172 native/WSL affected client/growing
  qualification pass to their separate recorded scopes.

## 0.4.39 development — native RX5500 qualification

- Correct VAAPI availability geometry to320x180; RX5500 rejects64x64 even when
  actual media encoding works. No media dimension or encoder-policy change.
- Negotiate only the measured native RX5500/Mesa26.2.4/radeonsi/kernel7.0.0-44
  runtime-rate profile and selected PCI render node; preserve opt-ins, existing
  WSL profile, cache invalidation and unqualified fixed/switching fallback.
  External6006/2018/5975kbps/same PID/clean decode and native consumers pass
  MIM-AMD-LINUX-001 to exact recorded scope; unsupported paths remain explicit.

## 0.4.38 development — exact WSL VAAPI native-rate qualification

- Default-off native VAAPI CBR submission is restricted to the qualified
  RX5500/Mesa26.2.4 D3D12 profile and matching optional engine capability.
  External high/low/recovery packets, final portable installed self-test,
  affected Non-Pro/Chrome/WebKit consumers and final preservation pass
  MIM-AMD-WSL-002. Explicit Software decode/filter and driver limits remain.
- Positive hardware proof is identity-bound and invalidated on runtime failure.
  Valid future-dated owned Push restart memory is treated as stale, using the
  lower of startup seed and remembered safe rate. Malformed/foreign/symlink
  memory is still refused. Wrapper pre-child failures now log explicitly.
- Stock Core/FFmpeg, authoritative INI, native Linux/Unraid defaults and the
  installed native Windows37 runtime remain unchanged. Cross-compiled Windows38
  is not a new native hardware qualification.
- Canonical Linux cross-compiler wrapper3774 requires at most GLIBC2.25;
  packaging rejects non-ELF/too-new ABI without overwriting a valid archive.
  Protocol/11 actual-wrapper argument guards, package negatives/determinism
  and final installed affected smoke/output pass; prior9497 matrix provenance
  remains separate rather than rerunning unchanged-source player matrices.

## 0.4.37 development — native AMF rate properties (scoped qualification complete)

- Explicit optional engine capability updates AMF target/peak on the owned
  encoder thread and fails closed on failed/ignored writes. Native external
  H264/HEVC high/low/recovery output, installed settings, eight Non-Pro rows,
  real800kbps recovery and Chromium/WebKit HLS pass their affected scope.
- Windows H264 AMF CBR negotiation and property+produced-progress ACK integrate
  with the existing owned protocol. Linux/old-engine/Windows QSV remain gated.
- Explicit D3D11 render-target-only allocation, visible rectangles and SDR
  matrix/range preserve the upstream default. Direct scaler pixel checks pass
  34.75/34.79dB; optional AMF VideoConverter remains below28dB, not PASS.
  GPU deinterlace/bit-exact decoder certification remain unavailable.
- Final native38 protected files/INI/boot/power verification passes; original
  exclusive WSL ownership is restored. See MIM-AMD-WIN-002 compact result.

## 0.4.36 development — WSL encode-only resize

- Default H264 VAAPI Software-decode resize on WSL/d3d12 now uses CPU scale
  before NV12 upload, avoiding the independently reproduced Mesa VPP crash.
  Keep encoder/size/cadence/captions, custom templates and native Linux/Unraid/
  full-GPU/other backends unchanged. Installed MIM-AMD-WSL-001 scaled/remote/
  Fixed/Direct/HLS/growing/HDMI and final stock/runtime/INI gates pass. Native
  AMF35 scope is also complete, with explicit unsupported driver/rate limits.
  No Core/engine/INI change or publication.

## Unreleased0.4.35

- MIM-AMD-WIN-001: native AMF system-memory encodes reuse existing software
  deinterlace/scale templates instead of dropping Auto/On filtering. Off,
  explicit caller filters/hardware surfaces, Copy and Linux remain unchanged.
  AMF's configured speed preset uses its actual `-quality` option. Actual
  Android .34 producer argv exposed both omissions; installed output/consumer
  qualification of this correction remains required.

## Unreleased0.4.34

- MIM-AMD-WIN-001: native Windows AMF/D3D12 encoder availability probes use
  320x180 instead of 64x64. An identical installed RX5500 comparison fails
  only at 64x64; the invalid synthetic geometry blocked Android HLS startup.
  No safe client override exists for the provider's private encoder preflight.
  Linux/Unraid probes, engines, INI and stock Core are unchanged. Installed
  consumer qualification remains required; API support is not runtime-rate PASS.

## Unreleased0.4.33

- MIM-INTEL-WIN-001 native185 Intel qualification completes to explicit
  supported/unsupported/failure scope, including both adapters' native output/
  pixels/rates and actual Non-Pro/browser recorded/growing consumers. Protected
  stock36/engines/effective INI/setup and final tuner/owner/power cleanup verify.
  Windows QSV production in-place, HEVC reset and VAOn12 limits stay explicit;
  older Chromium153 WS fallback is not relabelled PASS. No new runtime binary,
  Pro/WSL/server-Core change or publication in the final continuation.

- MIM-INTEL-WIN-001: Windows status records now carry the wrapper's exact
  OS creation identity. Status ignores reused/mismatched PIDs; older records
  retain a creation-versus-recorded-start check. An actual old job on185 was
  falsely attached to csrss.exe after reboot, blocking idle diagnostics.
  No process is stopped and unmatched metadata is preserved for review.
  Linux liveness, engines, authoritative INI and stock Core stay unchanged.
  Both wrappers build; installed qualification remains in the parent task.

## Unreleased0.4.32 / 0.4.31

- MIM-WIN-003 / WSL-001 / WSL-003 actual native and Windows-hosted Docker
  qualification is complete to available RTX2060 scope. Non-Pro and both host
  browsers, rates/growing/seek/CC/fallback/restoration retain separate native/
  WSL evidence. Safe VAAPI MPEG2 encode-only output is qualified; unavailable
  MPEG2 decode, crashing GPU filters and HEVC timeout are not PASS. Stock,
  settings and final idle state are preserved; no Pro/publication update.

- On the strictly identified WSL2/d3d12 VAAPI path, use a valid320x180 encode
  preflight instead of the rejected64x64 picture (driver minimum width160).
  Native Linux/Unraid VAAPI and other backends keep their qualified probes.
- Zero-B H264 VAAPI without explicit references uses one reference on that
  same WSL path. Installed-engine default output reproduced invalid references;
  guarded output from the real MPEG2 fixture strictly decodes. Explicit caller
  references/B-frames and other codecs/platforms are preserved. No engine/Core
  replacement or full-GPU MPEG2 capability is implied. MIM-WSL-003 owns actual
  consumer qualification and restoration; not published.

## Unreleased0.4.30

- Allow the existing explicit Linux growing GPU-decode opt-in only with an
  actual compressed-video caption-tap claim on a local stock-controlled input.
  Absent/off/unclaimed/native-Windows behavior stays unchanged. Client settings
  cannot correct this wrapper-owned caption/decoder policy; no Core workaround.
- Both wrappers/native guards/package pass, engines unchanged. Normal manager
 1530 stock226 and actual Non-Pro1248 growing NVDEC/NVENC/CC/HDMI/three seeks/
  settings-power restoration pass (MIM-WSL-002). Stop/release final0/0/0 verified.
  No growing Push runtime-rate, other GPU or publication claim.

## 0.4.29 (unreleased)

- Recognize a strict Microsoft/WSL2 kernel plus character /dev/dxg when
  deciding whether Auto may run the real NVIDIA encoding preflight. VAAPI's
  WSL candidate also requires a character DRM render node. Visibility alone
  never advertises a usable encoder. Capability reporting uses the same gate.
- Non-Pro WSL Direct reproduced requested_encoder_unavailable because the
  native NVIDIA device-name heuristic rejected GPU-P. The already qualified
  explicit Web CUDA pipeline established that this was not missing hardware.
  Client pinning would mask, not fix, the runtime's Auto selection defect.
- Native Linux/Unraid vendor rules, Windows selection, explicit policies,
  FFmpeg/ffprobe engines and INIs stay unchanged. Pure WSL/native negative
  assertions, full MIM tests and both wrapper builds pass; actual consumer
  qualification remains under MIM-WSL-001, not implied by these tests.

## Owned Push cooldown queue (0.4.28 development, 2026-12-06)

- Preserve a valid same-generation bounded request until native cooldown
  completion. Previously it was removed before checking that cooldown, so
  the public controller could remain pending without an engine command.
  Stale/invalid/duplicate and ambiguous-confirmation guards remain intact.
- Real Windows broadcast acceptance exposed this under MIM-WIN-003. The new
  deterministic regression fails on0.4.27 and passes with this correction.
  Engine/Core/INI bytes are unchanged; installation and consumer tests are
  separate acceptance gates.

## Windows growing Push (0.4.27 development, 2026-12-06)

- Enable the already negotiated H.264 NVENC mailbox for Windows growing-file
  Push jobs. Keep the existing file follower, timestamps, rate bounds and child
  containment. Growing snapshot startup identities cannot inherit completed-file
  restart memory; Linux active-input restrictions are unchanged.
- The installed0.4.26 fails the new external generation test;0.4.27 passes real
  input growth, same encoder identity, bitrate output, clocks and full decode.
  Consumer acceptance remains MIM-WIN-003, not this native checkpoint.

## Windows NVENC / owned Push (0.4.26 development, 2026-12-06)

- Extend the existing H.264 NVENC rate hook and owned stock Push mailbox to
  Windows. Windows QSV and other unqualified encoders remain unavailable.
- Use atomic Windows replacement, a kernel-owned liveness marker and a
  kill-on-close child job. Poll bounded control requests even with idle stdin;
  require native average/max-rate receipts and subsequent output before ACK.
- Keep caption-safe GPU negotiation explicit. Engines, live INI, stock Core
  and original FFmpeg are not replaced. Native measured-rate, clock/decode and
  two-owner abrupt-stop tests pass; consumer qualification is MIM-WIN-002.

## MIM-NVENC-003 extended RTX2060 qualification (2026-12-05, unreleased)

- Add bounded external active-file, four-encoder and HEVC feasibility tools.
  Verify actual growing bytes, same encoder identity, high/low/recovered
  output, timestamps and complete decode rather than accepting command ACKs.
- Existing0.4.25 wrapper/engine/provider bytes remain installed unchanged.
  Actual clients and delivery recovery are separately owned by WEB-158 and
  TRANSPORT-034. Their loader defects are corrected client-side, not by
  changing stock Core or adding producer restarts. HEVC feasibility does not
  advertise a new adaptive client capability.

## In-place NVENC control (0.4.25 development, 2026-12-05)

- Extend the existing explicit Linux H.264 runtime profile and owned Push
  generation mailbox to NVIDIA NVENC, with its own CBR/zero-lookahead options
  and separately negotiated revision. QSV-only options never reach NVENC.
- Paired native rate receipts plus subsequent output are required; API errors,
  stale/duplicate commands, unsupported codecs/platforms and absent opt-ins
  retain fail-closed behavior. All four engine binaries remain unchanged.
- RTX2060 external measured6->2->6Mbps and installed settings6->2->2.5Mbps
  tests pass with continuous clocks/clean decode and the same process. Owning
  results/MIM-NVENC-002 records consumer qualification and exact exclusions.

## Software-frame deinterlace mapping (0.4.24 development, 2026-12-05)

- Restore existing software filter templates for mapped CPU-decoded NVENC and
  software encoding. The consumed legacy flag previously left interlaced input
  woven. Respect Off and explicit caller filters; Copy/native/full-GPU paths,
  stock Core, all engines and authoritative INI remain unchanged.
- MIM-DEINT-001 owns failed-before pixels, argv regressions, wrapper/package
  builds and normal-manager/affected consumer qualification. No publication.
- Installed225 active-file/growing input also passes actual software-decode/
  NVENC filtering and finite EOF/cleanup; no new tuner, configuration or image
  package required. External runner uses existing host Python, not an assumed
  Python installation inside the minimal runtime image.

## NVIDIA preflight correction (0.4.23 development, 2026-12-04)

- Use a bounded320x180 NVENC availability sample: RTX2060 rejects the old
  64x64 sample despite working real encodes. Other backends, cache/timeout
  behavior, all four real engine hashes and the installed INI are unchanged.
- Full native tests, argv/cache negatives and Linux/Windows wrapper/package
  builds pass. Actual stock225/Linux NVDEC/filter/NVENC H.264/HEVC output and
  Non-Pro/browser playback/adaptation checks pass their recorded scopes.
  Windows GPU, Pascal and NVENC in-place bitrate control are not claimed.

## Owned Push selected audio (unreleased, 2026-12-02)

- Apply authorized exact-source audio ordinal only to the single primary audio
  map; preserve the qualified optional subtitle map and caption sidecar. Reject
  unknown extra maps, malformed/foreign and symlink selectors.
- Full native/negative/package tests and both wrapper builds pass with all real
  engines unchanged. Stock232092800/Non-Pro1222 actual STV/440Hz HDMI/seek/source
  reset/disabled fallback pass. No Windows runtime or publication claim.

## Keyframe/full-GPU follow-ups (unreleased, 2026-12-02)

- MIM-SEEK-003 bounds compressed keyframe/header preroll, with accurate decoded
  content, selected-audio/CEA, source refusal and pre-output fallback. GOP15/60/
  120, parent/cancel/EOF/concurrency pass; warm bytes248-275ms vs1051-1096ms3s.
- MIM-SEEK-004 adds explicit QSV decode/VPP/encode hardware surfaces, source-rate
  correction and bounded exact rational A53 mapping.360 original tuple payloads,
  moving-field quality/cadence/audio, exact EOF, blocked cancel and two GPU owners
  pass. Warm bytes161-175ms are NOT installed client seeks. Four Non-Pro stock
  Pull/Hardware output consumers/ordinary seeks/HDMI pass with settings restored.
- External qualification only: no installed route/default/Core/engine/INI change.
  Custody/profile/adaptation and persistent transitions remain unqualified; one
  CPU/QSV comparison exit is unproven after8+24passing repeats, not claimed fixed.
  Diagnostic exit capture and UNKNOWN-safe scratch custody added. START-003
  separates native/client clocks and finds no further safe unnecessary wait.
  Exact results in owning003/004 and Android024; raw retirement is recoverable.

## Pinned persistent-worker readiness study (unreleased, 2026-12-02)

- MIM-SEEK-002 adds external pinned9.0.1 selected-AAC/TCP/A53/epoch worker and
  actual decoding/spectral/clock/concurrency/cancellation/source-refusal/EOF/
  parent-loss tests plus CPU field-motion pixel oracle. Real232QSV streaming
  and exact owned scratch/stock20 cleanup pass; qualified engine bytes unchanged.
- Production NO_GO, not a runtime route: filtered warm socket bytes1.04-1.31s
  are no win over current~0.7-0.9s GPU consumer frames. Full GPU/policy/plugin
  custody/actual persistent consumers remain unqualified. Natural EOF releases
  hardware; do not claim QSV resume after a NULL drain. No install/default/Core
  change. MIM-START-002 declines unsafe metadata cache; provider owns the proven
  capability-cache correction. Exact limits in results/MIM-SEEK-002.

## Bounded obsolete Push shutdown and external seek study (unreleased0.4.22, 2026-12-02)

- Optional negotiated Linux fast-stop handles only abandoned isolated regular-
  completed-file Push encode output. Preserve normal EOF/STOP/raw/growing/
  Direct/DVD/conversion/old callers. Bounded reservation/rewrite/header phase
  logs improve attribution without proxying media or claiming frame timings.
- Both wrappers, eight boundary cases, full native/real-media/provider/package
  suites and current1214 Non-Pro both Exo/GSY/CEA/audio/seeks/EOF pass; stock20,
  engines/INI and final idle state verify through normal-manager232 install.
- External same-context QSV seek measures~147ms first-packet benefit with strict
  epoch/refusal checks. Production NO_GO, not an installed persistent route;
  pinned engine/AAC/socket/caption-clock/concurrency requirements unqualified.
  Canonical experiment and compact results record the boundaries. No release.

## Hardware cache and bounded QSV budgets (unreleased0.4.21, 2026-12-01)

- MIM-CACHE-001 removes only a proven failed preflight identity, including its
  render device; good probes do not expire and bitrate changes reuse them.
- Both wrappers/full native suite/stock232 Non-Pro recovery pass to the owning
  result's scope. Low-QSV-budget consumer qualification remains in progress.

## TRANSPORT-005 caption-safe GPU Push (unreleased, 2026-12-01)

- Reuse qualified GPU decode/filter/encode only with an actual original-video
  caption listener claim. Negotiated profiles may wait at most2s for replacement
  reservation; old callers gain no wait. Fix reproduced seek replacement before
  Android FLUSH without Core/INI/engine edits. Clear released claim state.
- Both wrappers/full native suite and three Linux Non-Pro Push GPU/caption/
  seek rows plus HLS control pass; protected stock20/four engines unchanged.
  No Windows runtime/live/WAN/all-vendor claim or publication. Compact result
  records exact hashes and linked Android deployment limits.

## TRANSPORT-003 continuous Push control (unreleased, 2026-11-28)

- Validate optional profile ownership; use bounded per-generation local mailbox
  and require encoder reset plus produced progress before ACK. Preserve normal
  stock media/stdin/control/STOP and ordinary legacy callers. Reject duplicate,
  stale, unsupported and filesystem-alias requests. Cleanup only known owned
  generation files after exit; foreign content/symlinks remain untouched.
- Both wrappers build (Linuxc388c208/Windows4a54de89), four engines unchanged;
  full native suite passes. Actual Linux QSV same-process output changes and
  affected Non-Pro1195 rows pass with stock Core unchanged. Linux H.264 QSV
  completed-file scope only; no Windows/live/raw-pipe/all-vendor claim/release.

## 0.4.20 release preparation - 2026-11-26

- User-authorized beta publication includes the qualified stock-compatible
  runtime work below. Preserve stock FFmpeg/Core, source cadence, authoritative
  INI and optional per-session hardware/output/adaptation negotiation.
- Current mapping/probe/backend/caption/QSV/EOF/duplex/static checks pass;
  physical evidence remains scoped to recorded Linux/Windows/device rows.

## SETTINGS-005 hardware backend selection (unreleased)

- Consume a scoped owned-Direct hardware backend pin, advertise optional
  revision1 and refuse unavailable pins without changing encoder or shared INI.
  Preserve Auto/ordinary callers and qualified FFmpeg/probe engines. Closed
  values/platform/copy/software guards prevent private option leakage.
- Both wrappers and native18pin/full mapping/caption/QSV/EOF/duplex tests pass.
  Normal plugin manager232 deployment,12real QSV/VAAPI output/seek/quality rows
  and Non-Pro4Direct/HLS routes/8seeks/2FF/2AMF refusals/HDMI pass;210prefs/CC/
  power restored, final activity/provider0, stock20/INI/engines unchanged.
  No Pro/175/Windows/vendor-wide execution/publication claim; compact results
  retain exact scope after raw retirement.

## FIXED-002 VAAPI recording-seek captions (unreleased)

- Repack A/53 caption tuples with FFmpeg's existing metadata-only ccrepack
  filter before caption-preserving H.264 VAAPI encoding. Preserve hardware
  decode/filter/encode, pixels, actual cadence, captions, other backends, Copy,
  shared INI and the qualified FFmpeg/FFprobe engines.
- Exact broadcast153.090s seek reproduces packed-header ENOSPC before the
  correction. Isolated90-frame Off/Auto output at153.090s and419.527s decodes
  cleanly with captions. Native mapping/teardown/EOF/duplex/policy/package
  guards pass. Normal-manager232 deployment and Non-Pro11routes/33real-source
  seeks plus FF pass; independent HLS captions/motion/audio and IJK motion/audio
  HDMI verify output.210prefs/CC/power restored, final activity/provider0.
  No Pro/Windows physical, instant-seek or native Web VAAPI claim/publication.

## MIM-PROBE-001 TS encode discovery (unreleased)

- Enforce a bounded5s analysis floor on known TS encode inputs, after either
  normal or cached option mapping. A cached probe record is not metadata
  injection into FFmpeg. Preserve Copy/stdin/non-TS, larger/auto budgets and
  actual cadence; never force FPS or edit the authoritative INI.
- Reproduced delayed MPEG-2 sequence headers causing90kFPS / VAAPI error24.
  Rebuilt wrappers and normal-manager232 old/current actual VAAPI/QSV/software
  output tests pass with unchanged engines, stock20 and shared INI. Android
  115/92df378a completes18Non-Pro routes plus affected Source6 policy/failure/
  compatibility/UI/HLS gates, with210prefs and zero owned sessions restored.
  No Windows runtime/vendor-wide/publication claim.

## MIM-OUTPUT-001 per-session encoder policy (unreleased)

- Add scoped consumed Direct encoder policy: server default, prefer hardware,
  software only and hardware only. Override only in process memory; refuse
  unavailable explicit policy without software/copy fallback or INI edits.
- Rebuild both wrappers against unchanged engines. CPU-only executable guards,
  real CPU output and installed232 QSV/software isolation/seek proof pass;
  actual Windows/every-vendor policy support is not certified. Affected Non-Pro
  software/QSV/HEVC/status gates and native mapping/raw/owned-stop regression
  pass; real HEVC segments decode independently on the unchanged wrapper.
  Initial HEVC repeat/provider502 remain unproven, no speculative GOP fix.

## Unreleased0.4.20 - Windows caption-claim forced-stop lease

- Keep the atomically owned Windows caption job marker on a non-inheritable
  delete-on-close OS handle. A stock Java8 forced stop must not leave a dead
  MIM job occupying a UDP slot and reject the next Direct seek with409.
- Actual185 Java8/native before/after probe: live marker remains visible and
  readable; forced-stop removal fails before and passes afterward, unrelated
  file preserved. Client-only cleanup cannot safely release a different,
  stock-Core-owned encoder's marker; this bounded fix belongs to MIM.
- Linux claim behavior, Core, drivers, user INI and four qualified FFmpeg /
  FFprobe engines are unchanged. Wrapper builds and affected mapping/pipe/
  teardown tests pass. Paired development FFmpeg Plugin0.1.35; publication held.
- MIM-WIN-001 qualified scope now includes real Non-Pro completed/growing
  HLS/Copy/Direct/classic controls and native DVD, actual Chromium/WebKit
  recording/DVD/growing and isolated public-HLS EOF. Original37stock files/
  INI/settings intact, borrowed tuner/awake released and zero final custody.
  Windows in-place rate/full hardware decode, intermittent raw-QSV failure
  and independently diagnosed unchanged Portmaster remain explicit limits.

## Unreleased0.4.19 - MIM-WIN-001 Windows pipe/device qualification

- Supersedes internal0.4.18: independent32KiB Windows raw-input pump removes
  the1024-byte/50ms main-loop throttle while preserving stderr/control/EOF.
  Actual server Java8 proof:131KiB8.15s to34ms;1MiB plus17stderr bursts68ms.
- Software-frame H.264 QSV gets an explicit Windows D3D11 device(default0).
  The same real source fails automatic/adapter1 with FrameType0 and passes
  adapter0. Preserve caller-supplied devices/hardware frames, other codecs and
  platforms; no stock Core, driver, qualified engine or saved INI replacement.
- Both wrapper builds and scoped device/EOF/duplex/control guards pass.
  Installed consumer acceptance remains tracked in MIM-WIN-001; no release.

## Unreleased0.4.17 - ordinary Fixed QSV caption queue

- MIM-QSV-001 independently reproduces SIGSEGV in Intel oneVPL26.1.2's
  asynchronous H.264 worker, without any client. Keep one caption-bearing
  system-memory frame in flight for mapped Linux H.264 QSV encoding.
- Preserve A/53 captions, GPU encoding, requested bitrate/VBV, filters and
  cadence. Native passthrough, hardware-frame input, HEVC, other vendors and
  the already-qualified adaptive profile are unchanged. No driver upgrade,
  FFmpeg-engine rebuild, Core modification or INI migration.
- Both wrappers rebuild against four unchanged engines; new9-case mapping
  regression, existing control/EOF6/duplex/signal/media/package gates pass.
  Device qualification is tracked in MIM-QSV-001, not inferred from argv tests.

## Unreleased0.4.16 — opt-in Linux-QSV runtime integration

- Add a negotiated runtime-control revision and consume the private opt-in;
  reuse existing videorateadapt for mapped Direct and native Web file argv.
  Select the qualified CBR/zero-lookahead profile only in the eligible scope.
  Copy/pipe/other encoders/Windows/site-off preserve ordinary behavior.
- Runtime-only control does not consume caption listener slots. Both wrappers
  build with four unchanged qualified FFmpeg/FFprobe engines; mapping, exact
  raw EOF and blocked-duplex/signal regressions pass.
- Actual settings test and WebKit output-rate/GPU-process evidence pass;
  consumer qualification is separately recorded, not universal vendor approval.

## External rate-control proof2026-11-24UTC (test tooling only)

- Add standalone installed-engine QSV baseline/adaptive experiment and eight
  measurement guards. Actual same-process6->2->6Mbps output, clean HLS decode
  and timestamps pass on stock232 with unchanged protected/runtime/INI bytes.
  No production capability, runtime patch, client integration or release.

## Unreleased0.4.15 — responsive owned HLS

- Advertise responsiveHlsRevision1 and consume the negotiated Direct-only
  encoder flag. Actual H.264 QSV segment/M3U8 output uses forced IDRs; Copy,
  software, other GPUs, continuous TS and legacy Direct/Fixed stay unchanged.
- Build Linux/Windows wrappers without changing the four qualified engines.
  Add scoped mapping negatives and actual software HLS startup/pacing proof.
  No installed runtime, INI, public release or physical certification change.
- Correct stale static validation: derive version from release metadata and
  check the qualified HUP-drain/real-EOF path instead of requiring the old
  premature-close call. Existing exact EOF/duplex behavior tests remain intact.

## Task reconciliation2026-11-20 (documentation only)

- Record completed Linux raw-EOF acceptance and retire duplicate pending
  MIM-FIXED-001/002 specs to the completion ledger, referencing their owning
  plugin and checked transport matrix. Independent vendor/release/Windows
  conditions remain explicit. No binaries, engine hashes or release changed.

## Unreleased0.4.14 — bounded Linux raw-media duplex forwarding

- Prevent raw stdin writes from blocking FFmpeg stderr drainage and parent
  signal handling. Queue at most64KiB; poll child writability and preserve all
  pending bytes before EOF. Control mode and Windows forwarding are unchanged.
- Deterministic1MiB/17diagnostic-burst regression fails before and passes after;
  raw backpressure SIGTERM and exact EOF6/control/isolation pass. FFmpeg/probe
  engines and authoritative INI remain unchanged. Field qualification pending.

## Unreleased0.4.13 — raw-stdin EOF preservation

- Drain buffered raw media even when poll reports HUP; close child stdin only
  after read returns actual EOF. Before correction1025bytes became1024 and a
  real18432byte still DVD lost video after its NAV packet. Six synthetic
  count/hash cases pass after correction. MIM-STDIN-001/Web WP08-006; existing
  control Stop/process isolation remains required. Candidate not yet installed
  or published; FFmpeg/probe engines and authoritative INI are unchanged.

## Unreleased 0.4.12

- Fix subtitle-only output for an unmapped stock Fixed command. Preserve
  FFmpeg automatic A/V selection; extend all subtitle maps only when the
  caller already supplied explicit stream maps. Keep original codec/language
  selection and engine binaries unchanged. Parent STOCK-005/MIM-MAP-001.
- Qualify the local candidate through the actual stock232 plugin manager:
  unmapped Fixed/DVB, unavailable-endpoint fallback and owned Direct/DVB
  seek/pause pass on Non-Pro25, with HDMI picture/caption confirmation.
  Stock Core/FFmpeg/INI remain unchanged; no public release is implied.

## 0.4.11 - 2026-10-09

- Published3 assets with bullet-point beta notes; independent public downloads
  match GitHub digests. Paired catalog update submitted as plugin-repo#127,
  awaiting upstream merge/aggregate generation. No server installation implied.

- Prepare the approved paired Linux/Windows MIM wrapper release with explicit
  ownedDirectStreams negotiation. The existing FFmpeg9/FFprobe engines match
  the independently downloaded0.4.10 packages exactly; no engine or driver
  rebuild is required for this wrapper-only feature. Linux CLI/lifecycle/crash
  tests, static checks and deterministic packaging pass. Windows is cross-built;
  no new Windows physical/GPU result is inferred.

- Advertise explicit ownedDirectStreams support so the Standard plugin can
  refuse older wrappers that forward Direct/deinterlace markers into FFmpeg.
  Affected CLI/mapping/lifecycle/crash-containment suite passes; plugin-owned
  stock175 candidate has execution/ABI preflight and preserves INI/Core/stock
  FFmpeg. Actual Linux owned playback/recovery is qualified in the linked
  Android DEVICE-002 scope; new Windows-wrapper physical proof is not claimed.

- Close MIM-FIXED-003 caption/subtitle transport validation using the existing
  Linux/Windows Direct and caption gates plus the final stock `.175` HD200
  compatibility run. Timed CEA, preserved Teletext/DVB PIDs, completed/growing
  lifecycle, program transitions, fallback, and cleanup pass; the extender
  remains on its unchanged legacy path.

## 0.4.10 - 2026-09-29

- Added and validated the Direct-session deinterlace policy contract. Linux
  VAAPI reports and uses full-GPU decode/encode for Auto, On, and Off. Windows
  Haswell QSV reaches full-GPU with Off and retains the truthful mixed fallback
  for Auto/On when QSV VPP rejects the interlaced surface contract. Non-Pro
  Android playback, seek, pause/resume, caption-side-channel, and teardown
  gates pass against both platforms.
- Rebuilt both targets and passed static validation plus the complete MIM
  lifecycle/media install suite. Linux `ffmpeg_MIM` SHA-256 is
  `79640cb17e6fd25a81920b73721cd417c8761ef50933a525a004c167481943ee`;
  Windows `SageTVTranscoder.exe` SHA-256 is
  `916540ab559d2277c2e6ac96998382704266ce7ff4e4e82556d65cc8d24e7d89`.
- Added a bounded `--mim-hardware-test` JSON diagnostic using a temporary
  synthetic MPEG-2 fixture. It independently exercises decode, hardware
  scaling, H.264 encode, the complete GPU pipeline, software fallback, and the
  Windows D3D11VA-decode/software-scale/QSV-encode compatibility path without
  reading user media or changing the live INI.
- Verified on the Windows Intel HD 4600 host that QSV H.264 encode passes but
  native QSV MPEG-2 decode/filter/full-pipeline initialization fails with MFX
  session error `-9`. The compatibility path passes; legacy K1100M CUDA/NVENC
  continues to fail on the missing modern `cuMemAllocAsync` entry point.

- Fixed Windows capability discovery when the plugin runtime is installed
  under `Program Files`. MIM now launches FFmpeg directly with
  `CreateProcessW` instead of passing the first quoted path through
  `cmd.exe`, captures stdout/stderr through an inherited pipe, and enforces a
  bounded native timeout for hardware encoder preflights.
- Commissioned the fix on the Windows SageTV test server. Intel QSV and
  software H.264 each passed a real one-frame encode; the legacy Quadro
  K1100M NVENC path failed its real preflight because its driver lacks the
  modern `cuMemAllocAsync` CUDA entry point. Capability output therefore
  selects QSV and accurately marks NVENC, AMF, and D3D12VA unusable on that
  host instead of treating every compiled encoder as working hardware.

## 0.4.9 - 2026-09-20

- Documented MIM as the runtime used by the optional SageTV FFmpeg plugin DVD
  transform provider. MIM continues to own `-sagetvdiscstream` and the
  `dvdStreamTransform` capability; SageTV Core no longer contains the custom
  command, capability parser, executable resolver, or process manager.
- Added MIM 0.4.9 compatibility for SageTV's historical `-dumpmetadata`
  contract on current FFmpeg. Metadata probes already replace the removed
  private switch and force info logging; they now also translate only modern
  `Stream #N:M` indexes back to the `Stream #N.M` syntax consumed by the
  unchanged stock SageTV `FormatParser`. Linux and Windows use line-buffered
  stderr adapters, ordinary playback/transcode output remains untouched, and
  the adapter remains active when diagnostic child-stderr logging is disabled.
- Passed fake-child and real FFmpeg 9 Matroska metadata tests, including
  duration, H.264 video, AC3 audio, and DVD-subtitle discovery. A full physical
  reindex on the isolated Vibe server restored `Beauty And The Beast.mkv`
  without rewriting it: SageTV changed from zero duration/streams to 2:09:14,
  2151 kbps, H.264, two AC3 tracks, and DVD subtitles. Other imported MKV/AVI
  entries were restored through the same normal metadata path; stock `.175`
  and all media bytes were left unchanged.
- Fixed the matching stock MiniPlayer playback command that follows imported
  MKV discovery. When SageTV omitted `-vcodec` and requested its historical
  `-f dvd` transport, the no-trigger copy path previously retained that DVD
  muxer and FFmpeg rejected copied H.264 before emitting media. MIM now applies
  its established DVD-to-MPEG-TS remux mapping on that path and removes legacy
  `-vsync`/`-async` controls that are incompatible with stream copy. A real
  FFmpeg test emits and fully decodes H.264/audio MPEG-TS, and physical Media3
  hardware playback on `.25` against isolated `.232` passed startup, FF, REW,
  pause/resume, and visible-video verification without changing the MKV.
- Restored Linux executable metadata on every maintained shell entry point so
  fresh GitHub and Unix checkouts can run validation, build, diagnostic, and
  update scripts directly. Repository CI now uses the current Node 24-based
  `actions/checkout@v7` action.
- Added narrowly scoped compatibility for SageTV's historical imported-video
  thumbnail command on FFmpeg 9. Recognized thumbnail jobs now discard the
  removed `-minpixvar`/`-minpixnumframes`/`-minpixenergy` switches, translate
  numeric `-vsync` to `-fps_mode`, replace global `-deinterlace` with `yadif`,
  and convert the old x:y:w:h `crop=0:8:0:0` expression to the modern
  `crop=iw:ih-8:0:8` form. An exact real-FFmpeg integration generated and
  decoded a 512x288 MJPEG. The complete lifecycle/media suite also passed,
  including completed/growing input, join-in-progress, three repeated starts,
  decode integrity, teardown, and orphan checks; normal transcodes are outside
  this compatibility gate and remain unchanged.
- Prepared v0.4.8 source for public GitHub development with consistent
  contributor, security, third-party, source-only CI, task, handoff, and
  unified-workflow documentation. The repository does not publish a container
  image; generated binaries remain ignored commissioning artifacts.
- Raised the completed-file warm probe cache from the unsafe 64 KiB/100 ms/128
  packet shortcut to 512 KiB/500 ms/1024 packets. The old shortcut caused
  FFmpeg to emit the fixture's 0.5-second A/53 cues at roughly half cadence and
  accumulated about five seconds of caption drift while video and the SageTV
  timeline remained correct. Wrapper fallback defaults and regression tests
  now enforce the safe values.
- Rebuilt and deployed only the 0.4.7 MIM wrapper through the appdata update
  path; no container image rebuild was required. The deployed wrapper SHA-256
  is `4b73733245dfe4ae83a17b90f6e315f7bf2a36daf52290671ad16e057b138993`.
- Passed the exact 0.4.7 hardware-only seven-selection Android matrix and the
  row-14 Fixed/MIM and Push caption/timeline gates. The stable middle cue is
  within one second of the visible STV time and no longer covers the timeline.
- Passed the repeated Fixed/MIM synchronization gate after server-owned FF,
  REW, and FF_2. Each seek recovered real A/V and stable captions in 328-331
  ms; final caption/media-clock cadence drift was 4 ms. The retained Android
  screenshot is `20260830-191129_caption-media3-fixed-visible.png`.

- Disabled completed-file MPEG-TS seek preroll by default after physical
  testing proved its hidden five-second input seek could shift SageTV's
  reported timeline and A/53 caption presentation by approximately five
  seconds relative to the visible generated clock. Exact SageTV seek times are
  now preserved by default; the old workaround remains an explicit opt-in for
  a decoder/GPU combination that genuinely requires it.
- Added default and opt-in dry-run regression coverage so the normal path must
  contain only SageTV's requested `-ss`, while the compatibility setting still
  produces the older bounded input/output-preroll command when enabled.

## 0.4.7

- Closed the previously retained Android commissioning failures: IJK passed
  repeated completed playback plus four 2.1/5.1 live changes, and legacy
  ExoPlayer software decode passed prerecorded pause/play and the full control
  sequence. MIM remains disabled by default pending exact-release repetition
  and physical AMD/NVIDIA tests.
- Packaged and installed the exact 0.4.7 Linux output on the isolated Unraid
  test server through the verified component-only appdata update. The update
  passed hash, restart-health, status, backup, and rollback gates without an
  image rebuild or any restart of protected production services.

- Generalized caption-preserving input decode from QSV to QSV, VAAPI, and
  NVENC. When `preserve_a53cc=true`, FFmpeg decodes MPEG-2 in software to retain
  `AV_FRAME_DATA_A53_CC`, then still performs GPU filtering/upload/encoding and
  writes the station's existing captions with `-a53cc 1`.
- Added `closed_captions.caption_software_decode=true` as the cross-vendor
  policy. Older INI files without that key retain the prior
  `qsv_software_decode` behavior; explicitly disabling the new key restores a
  hardware-input-decode validation path.
- Kept generated timestamp caption injection strictly in the Android test
  fixture. Real recordings and live ATSC channels are never modified or given
  synthetic captions.
- Rebuilt both targets from pinned FFmpeg `n9.0.1` in the unified environment
  on 2026-08-30. Linux `ffmpeg.real`/`ffmpeg_MIM` SHA-256 values are
  `e57508fe3ceb35d93bb16efb0d43b069719f7de6d1782eee6409e6d9f1aa7754`
  and `ccb78765a843b7a146aa2311c91df12aae4e17786c57ceaf41a74cf7765189f7`;
  Windows `ffmpeg.real.exe`/`SageTVTranscoder.exe` values are
  `32d28a80b8c8bd01f541665bf0bd503c540fddec48d3393d990a7ccfa6a58586`
  and `3501282d08ad327036f54f10915e7da105fa494272371dda520bc7af816f2107`.
- Passed the complete non-Android 0.4.7 gate on the rebuilt unified image:
  installer backup/rollback, MIM mapping/control/crash containment, completed
  A/V, growing join-in-progress, three repeated switches, complete decode, and
  no orphan processes. First output measured 1610 ms for the partial join and
  175-177 ms for the complete repeated starts.

## 0.4.6

- Changed the Linux automatic hardware preference to
  `vaapi,qsv,nvenc,software` after FFmpeg 9 QSV stress runs reproducibly exited
  with return code 139 on the commissioned Intel i915 host. VAAPI is now the
  tested Intel default; QSV remains an explicit experimental option.
- Defaulted hardware input decode off while retaining hardware encode. This
  keeps MPEG-2/A53 captions available to the encoder and avoids the unstable
  active-file QSV decode path.
- Added caption-preserving `-a53cc 1` output policy and physically verified
  visible CEA-608/708 through H.264/VAAPI Fixed playback.
- Added completed MPEG-TS seek preroll with output offset and MPEG-TS
  discontinuity/header resend so FF/REW and absolute jumps restart on usable
  decoder context.
- Added machine-readable `--mim-status` job evidence and fail-closed Android
  commissioning checks for backend, encoder, hardware-encode state, input,
  freshness, and cleanup.
- Deployed the exact 0.4.6 Linux artifact to the isolated Unraid container and
  passed Media3 Fixed/hardware prerecorded controls, captions, and four live
  2.1/5.1 changes. Telemetry proved fresh `vaapi`/`h264_vaapi` jobs and no
  active MIM jobs after either teardown.
- Deliberately invalidated the Intel render device and verified deterministic
  software fallback (`libx264`) through completed and growing-live Android
  playback, then restored and re-verified `/dev/dri/renderD128` VAAPI use.
- Isolated the MIM unit-test compilation in its temporary directory. Running
  the test suite no longer overwrites the validated Linux release wrapper or
  leaves `SHA256SUMS.txt` stale after a successful build.
- Added the common AI takeover, task, changed-files update, resumable unified
  gate, and handoff ZIP workflow without changing FFmpeg/MIM behavior.
- Forced INI build settings to LF in Git checkouts. This prevents a Windows
  fresh clone from appending a carriage return to `FFMPEG_TAG` and
  `FFMPEG_COMMIT` when `settings.ini` is sourced inside the Linux container.
- Removed the standalone FFmpeg/MIM Dockerfile, image bootstrap, cleanup
  helper, and temporary build-container lifecycle. Component launchers now
  delegate to the sibling `opensagetv-vibe-build-env` wrapper and reuse
  `opensagetv-vibe-dev`.
- Pinned the expected FFmpeg source commit and made component compilation fail
  if the unified image contains a different tag or commit.
- Updated build reports to identify the unified build-environment and internal
  toolchain rather than a separate builder image.
- Renamed the project and shared build-environment references to the
  `opensagetv-vibe-*` namespace without changing the FFmpeg/MIM binary ABI.
- Advanced the wrapper and FFmpeg build suffix to 0.4.5.
- Fixed the FFmpeg option/control regression and retained deterministic
  `videorateadapt`, `inactivefile`, EOF, signal, and descendant-process teardown
  tests.
- Stopped using the reduced probe-cache shortcut for active/growing files. A
  cache hit could omit audio or video depending on MPEG-TS packet order when a
  client joined an already growing recording.
- Added a bounded Linux hardware-encoder preflight. QSV, VAAPI, and NVENC are
  selected only after a real one-frame encode succeeds; a failed initialization
  falls through to the next backend or `libx264` before playback starts.
- Cached successful preflights by FFmpeg binary, backend, encoder, and render
  device, and prevented the same failed backend from being probed twice during
  one selection pass.
- Corrected NVENC hardware-decode filtering to use CUDA-native filters.
- Corrected VAAPI software-decode encoding with an explicit device,
  `format=nv12`, `hwupload`, and VAAPI scaling, and corrected full-VAAPI decode
  filtering.
- Added real media tests for completed recordings, growing MPEG-TS,
  join-in-progress playback, 29.97/59.94 fps input, repeated starts/teardowns,
  A/V presence and start-time alignment, full decode, and orphan detection.
- Built and checksum-validated Linux amd64 and Windows amd64 artifacts in the
  unified build environment.
- Commissioned Intel QSV, Intel VAAPI, and software fallback on Unraid. AMD and
  NVIDIA command construction is tested, but matching physical hardware and
  Android MiniClient commissioning remain release gates.
- Kept `MIM_ENABLED=false` as the stable runtime default.

## 0.4.4 extraction baseline

- Created the local FFmpeg/MIM extraction scaffold.
- Extracted the v0.4.4 wrapper, FFmpeg 9 runtime-rate-control patch, configuration, tests, diagnostics, and unified Linux/Windows toolchain.
- Rebuilt Linux amd64 and Windows amd64 FFmpeg, ffprobe, and MIM artifacts from source in one Docker container.
- Preserved Intel QSV, AMD VAAPI, and NVIDIA capability configuration; hardware decode defaults true.
- Confirmed install/backup/rollback tests pass.
- Recorded the then-unresolved live control regression and kept runtime
  activation disabled by default.
