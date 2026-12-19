# Handoff

## 2026-12-19 scoped 0.4.51 beta release

The [0.4.51 beta](https://github.com/opensagetv-vibe/opensagetv-vibe-ffmpeg-mim/releases/tag/v0.4.51)
is published from exact source `fa240c4`; repository CI, Linux/Windows
runtime builds and focused wrapper/media/caption/seek tests pass. Both release
archives were independently downloaded and SHA-256 matched. This does not
broaden the installed RX5500/Intel/NVIDIA host/source qualifications below.

## STOCK-020 RX5500 fixed-rate cold-start correction, 2026-12-17

MIM 0.4.51 is installed through the plugin manager on the stock `.185` AMD
Docker lab. Cold-start MPEG-2 to VA-API HLS at 1250-2500 kbps asserted in
Mesa before its first packet, but starting at 1000 kbps and raising the same
encoder after its first completed segment produced clean 2500/4000/8000 kbps
output (measured approximately 2468/4032/7973 kbps). The scoped default-on,
opt-out warm start applies only to qualified WSL AMD completed-file Direct HLS
without client-controlled adaptation. No model/IP is hardcoded. The Non-Pro
passed fixed 2500 kbps startup twice, seek and EOF, with measured H.264
segments reaching the 2.5 Mbps range. Chromium and WebKit passed their fixed
HLS start/seek/EOF checks. The Non-Pro adaptive-rate regression also passed
both rate changes, seek and EOF; test-only site opt-in was restored false.
MIM suite and Linux/Windows wrappers passed; engines and stock protected20
remained unchanged. Live/growing, AMD MPEG-2 hardware decode and separate Web
caption-after-seek are not qualified. Evidence: stock owner
`workspace/sagetvopen-sagetv-server-java11-gpu/output/results/STOCK-020/RX5500_RATE_20261217.md`.

## STOCK-020 RX5500 follow-up, 2026-12-17

MIM 0.4.48 corrected the measured-proof cache key: WSL recreates `/dev/dxg`
and `/dev/dri` inodes, so 0.4.47 sometimes lost its qualification after a
restart despite unchanged hardware. The installed 0.4.48 private plugin passed
6000/2000/2500 kbps packet measurement (5997/2017/2493) in one process, and
revision 1 remained available after an actual WSL stop/start. Stable device
numbers, selected adapter, driver package identity, Mesa binary digest and
engine identity form the new key; runtime failures still invalidate it.

An affected Non-Pro HLS startup then reproduced Mesa's `vl_vlc_get_uimsbf`
assertion with the original captioned MPEG-2 source, on both 60- and 90-second
fixtures. MIM 0.4.49 is installed privately via SageTV's plugin manager on
the stock `.185` Docker lab. For completed Direct HLS on WSL D3D12 VAAPI only,
it keeps the mandatory original-video caption side channel but omits the
duplicate in-band A/53 encode. Subsequent 0.4.51 Non-Pro tests above completed
the affected rate, seek and EOF gates. Do not generalize this to other
backends or publish it yet.
The server's runtime-rate opt-in must be true for this qualified path; the
initial Android test incorrectly left it off and launched legacy fixed-rate.

## STOCK-020 RX5500 in-place rate, 2026-12-17

MIM0.4.47 replaces the exact-driver VA-API rate allowlist with explicit
packet-measured per-device qualification. The private `.185` plugin manager
loaded it; the installed synthetic test measured 6004/2017/2493 kbps for
6000/2000/2500 in one encoder process with clean decode. Chromium/WebKit
each passed two in-place HLS steps, video, seek and EOF. The 0.4.47 cache
claim was corrected by 0.4.48 above. The site rate opt-in is restored off.
The Non-Pro active-rate row was subsequently completed on 0.4.51; genuine
live/growing remains open. Evidence:
`workspace/sagetvopen-sagetv-server-java11-gpu/output/results/STOCK-020/RX5500_RATE_20261217.md`.

## MIM-ADAPTER-001 — generic WSL adapter safety, 2026-12-16

An `AMD` Mesa selector on a mixed Intel/RX5500 host did not match Mesa's
observed `Radeon RX 5500` name. MIM source now probes the actual D3D12 VAAPI
adapter before accepting VAAPI encoder preflight and includes adapter/driver/
boot selection in the preflight cache key. This is independent of card model,
host address and test setup. Focused Linux C++ bridge test passes; no installed
plugin or physical client pass is claimed yet. Existing runtime bitrate
allowlists are unchanged pending measured per-card proof. Stock Core/FFmpeg
are untouched.

## MIM-INTEL-WSL-001 — exact-driver client rate sub-gate, 2026-12-15

Private manager `.37`/MIM0.4.44 in the `.185` isolated stock lab qualifies
opt-in completed-file Arc A750 VA-API bitrate control on the exact patched
Mesa26.3.2 digest. The earlier `.35` and `.36` browser attempts never sent a
rate command; their argument-gate mismatches were fixed. Chromium/WebKit
measured 2500 -> 2000 -> 2500 kb/s requests as about 2512 -> 1997 ->
2423/2531 kb/s on actual HLS video packets, with captions, seeks and EOF.
Non-Pro HLS passed 1000 -> 800 -> 1000 control, A/V, ordered seek and EOF on
the 90-second source. Ordinary rate-off regression passed in all three
clients. Both plugin test opt-ins were CAS-restored false. No Core/FFmpeg or
production server files changed; no public release. Underlying Mesa EOF and
other GPU/source combinations remain open. Evidence: stock owner
`output/results/STOCK-020/LOCAL_PC_ISSUES_AND_PATCHES.md`.

## MIM-INTEL-WSL-001 — installed full-GPU workaround 2026-12-15

MIM0.4.43 generic WSL D3D12 completed-file guard and the pinned patched
Mesa26.2.4 driver inside the `.185` stock Docker image pass UHD770 actual
Non-Pro/Chromium/WebKit Direct HLS GPU decode/filter/encode, captions, seeks
and bounded EOF. ArcA750 passes isolated complete-chain EOF. Manager `.21`
installed normally; stock20/20. Temporary catalog/listener retired. A bounded
Chromium same-session 2000/2500 kb/s control check passed but lacks external
packet-rate measurement, so client-facing in-place adjustment remains OFF.
The newer Mesa26.3.2 driver failure remains open; source untouched. Scoped
result: stock owner `output/results/STOCK-020/full-gpu-workaround/RESULT.md`.

## MIM-INTEL-WSL-001 — completed EOF sub-gate PASS 2026-12-15

MIM0.4.42 on exact Intel185 Mesa26.3.2 uses default-on `-stream_loop 1`
with frame-safe limits on both primary HLS and caption outputs for confirmed
completed Direct/Web sources. Opt-out false removes the loop/bounds in an
installed-runtime dry-run. Non-Pro, Chromium and WebKit pass actual seek,
captions and EOF; private manager.20, protected stock20, temporary catalog
retired. Original driver fault and in-place bitrate remain unqualified.
Evidence: stock GPU owner `output/results/STOCK-020/eof-loop-plugin/RESULT.md`.

## MIM-INTEL-WSL-001 - current Intel185 result 2026-12-15 UTC

Mesa26.3.2 driver079c1aad/image23e7d52a passes both-GPU standalone bitrate
qualification but fails installed ordinary Non-Pro twice at seeked-stream EOF
with exit139. WSL ELF core reaches Intel libigd12dxva64.so from Mesa
d3d12_video_encoder_flush, writing to unmapped r14+0x30. This matches the
earlier decoder failure site but does not prove caller/resource-lifetime cause.
Later diagnostic passes do not erase failure. Raw core rotated out before
owned copying; compact GDB stack/mappings/registers retained in stock owner
STOCK-020/mesa2632. Original MPEG2 hardware path also remains open.

Private manager0.1.42.20261215.17 loaded wrapper15a5ed67; exact failed
driver hash is refused before cache and VAAPI in-place capability0. Full MIM
suite passes with native owner scratch; the Windows-mounted scratch run timed
out in an unrelated raw-duplex case that passed natively. Both Linux/Windows
wrappers rebuilt with all four engines unchanged. Borrowed settings restored,
lab/rollback evidence retained stopped, temporary catalog/listener/four ports
released. Native stock37, OS/boot/drivers/service/power match baseline.
MIM-INTEL-WSL-001 remains open pending Intel root fix and affected live gates.

## MIM-INTEL-WSL-001 - earlier ordinary encode checkpoint 2026-12-15 UTC

Current separate Mesa26.3.2 baseline079c1aad/image23e7d52a passes build,
assertion-enabled11 finite source checks and both-GPU standalone same-PID
bitrate/clock/strict A-V/H264 decode gates. New lab0749d24c is running; prior
failedb6597528 remains stopped as stock020-upload-fence-startup-retained.
Temporary four test ports resumed. Private manager.16 acceptance is pending;
installed consumers remain UNQUALIFIED. The earlier batch closure below remains
historical and does not describe this resumed test session's resources.

Shutdown-drain driver188ea4df passed both-GPU standalone and UHD Chromium/
WebKit60s plus Non-Pro90s rate/seek/caption/EOF, but Non-Pro60s startup exited139.
Upload-fence drivercf614c8f fixes a source-confirmed missed dependency on already
submitted graphics uploads; four finite actual-source ordering/ASan/UBSan
cases and both-GPU standalone checks pass. Its first installed Non-Pro60s
startup also exited139. Two later diagnostic60s runs passed; those do not erase
the failure or establish cause. Overall qualification remains FAIL.

The first host debugger observer had an incompatible GLIBC; corrected passive
observation uses existing container tools and saw no fault on that later run.
No new failure backtrace exists. Minimum failure capture consumer-3l1yu6sq,
cache1f56d4c6 and historical failures/positive comparisons remain preserved.
Results: stock owner output/results/STOCK-020/encoder-destroy-drain and
encoder-upload-fence. Source19 patches/assertions and exact build metadata
are retained, with native and canonical Linux/Windows wrappers/ABI passing.

Normal manager0.1.42.20261214.15 is installed and loaded, wrapperd4391ae3,
refusing all seven failed hashes before capability cache; VAAPI runtime
capability0. Provider/engines/Web/stock bytes unchanged. All borrowed settings
restored; site and both Intel profile opt-insfalse. Idle labb6597528/image6d4f0b96
stopped; seven earlier rollback/failure containers and referenced images kept.
Catalog/listener and four test ports released; no owned Windows/WSL test lease
remains, unrelated user services/PowerToys Awake untouched. Native37/enrollment17,
boot/OS/drivers/service/power verified unchanged. Four redundant successful48s
videos recoverably retired; full SHA256 receipt and compact results retained.

Next: separate Mesa26.3.2 baseline from the official archive, verified against
its upstream announcement SHA256a517285d. Existing single-list/CQP/CBR-IDR and
two encode lifetime/order corrections apply independently of experimental
MPEG2 decoder patches. Source preparation/build is running in the unified
local container; no fresh driver or hardware PASS yet. User's requested scope
is normal Mesa development; no classifier workaround or publication occurred.
Intel still precedes AMD and the parent remains open.

## MIM-INTEL-WSL-001 — handoff imported2026-12-14; acceptance incomplete

The ordinary185 handoff was copied/extracted/verified and its three MIM patches
merged strictly here. Qualified Linux/Windows wrappers and unchanged four
engines, native suite, supported Linux ABI packaging, four real completed Copy
seek cases and AAC/MP2/AC3 Fixed bitrate packet equivalence pass. The packet's
GLIBC2.38 standalone binary was not installed. Source delta provenance lives
in the stock GPU project's deploy/intel185/open-gop folder.

Final actual Chromium/WebKit Software HLS authored captions, routine seeks and
EOF pass with private normal-manager packages. Web's existing Owned Stream
GPU Decode Off preference now works through optional provider discovery.
The intended UHD VAAPI in-place route fails ordinary startup with a Mesa
vl_vlc_get_uimsbf assertion, exit134 and no usable packets. It remains FAILED,
not a hardware limitation or rate pass; its relationship to the original
intermittent fault is unknown. Further fault replay/instrumentation is outside
this handoff. Non-Pro is ADB offline. Other candidate rate rows are NOT RUN.

Borrowed settings restored; site and both Intel profile opt-insfalse. Original
lab restored/stock20/healthy then stopped, failed candidate retained stopped,
network/package listener retired/released, native37/service/boot and17 local
enrollment/config files unchanged. Parent STOCK-020 remains open; original
investigation remains policy-blocked. Exact scope/builds/receipts:
stock owner output/results/STOCK-020/handoff-20261214/RESULT.md.

### Historical investigation and delegation context before handoff import

2026-12-14 delegation: user moves local Mesa source/build execution to185's
Codex, registered Mesa Intel185 at C:\temp_mesa. Its ordinary build/codec
validation task is running; avoid competing185 tests. The original complete
investigation received cyberPolicy and remains blocked in that Codex session,
not a fixed defect. Source/patch changes require explicit reconciliation with
this workspace. Parent STOCK-020 and original failure stay unresolved.

Current14:36UTC: Intel's original submission failure remains unresolved. The
external actual-Mesa sanitizer comparison is complete to a startup limitation:
ASan preload alone makes the unchanged driver refuse D3D12 device creation on
both GPUs; public API result0x887A0004. This is not a codec test or hardware
limitation. The idle retained lab is stopped exit0; finite leases and four
forwards released. Native37/container20
stock files, native service/boot and qualified engines stay unchanged. User
explicitly orders Intel first then AMD172 without a continuation question.
Current terminology is playback/encoder failure; retain exact raw signals.
The independent HLS-CONTINUITY-001 producer repair is installed through normal
manager as0.1.42.20261212.4/JARaed4893e, MIMc5fe6030 unchanged. Non-Pro, WebKit
and Chromium A/V/seek/caption/EOF pass. Actual installed-command strict output
also passes3/3. This does not resolve the separate Intel UMD submission issue.
Snapshots, pool-one, CPU submit/GPU completion serialization, allocator and
singleton trials failed. Open-GOP reference bookkeeping correction passes
actual helper sanitizers plus both-card progressive/TFF/BFF/1080i pixel/clock
gates but does not fix unrestricted submission failures. GPU surface-copy
trials also fail either stability or pixel quality and are not promoted.
Whole EndPicture recording/submission locking fails2/6 enabled, matching2/6
control; rejected. Actual Mesa ASan/UBSan instrumentation stays external;
its initialization failures do not clear the original playback failure.
Current opt-in remainsfalse.

### Earlier07:49 batch and previous integration evidence

Latest07:49UTC2026-12-12: common-launchc5fe6030 passes the final Arc Android
runtime/seek/EOF and same-PID1000/750/900 packet/DTS/strict-decode observation.
UHD Chromium/WebKit runtime/CC/seeks/EOF pass. Six passive and six untraced
UHD fresh-Watch175s replacements each reach actual decoder EOF. A separate
repeat's four EOFs then MCP timeout is retained as a distinct control failure,
not relabeled a decoder crash. Yet earlier00:29/00:39 c5fe6030 aborts134 remain
unresolved; canonical argv confirms filter_threads1 in the failed launch.
This is not a proven complete crash fix or general provider qualification.

The common guard is after rewrite_args, including Web/preflight passthrough;
exact driver/card/opt-ins, explicit caller workers, hardware frames/CC and
other-platform refusals remain. Canonical wrappers/native tests pass, all four
engines unchanged. Private normal-manager metadata0.1.42.20261212.3 remains
installed only in stopped lab185. Current driver stays nine-patch127a643e.
Rejected sync/resource-retain/deblocked-index trials are external only;36
additional worker/async comparisons (including controls) all pass and do not
justify another setting. No evidence establishes native AV1 concurrency as
the historical crash cause. Preserve unique failed receipts/stacks.

All borrowed185 resources restored: native37/container20 protected files,
same boot/power, native service Running,216 Android settings/serverCC, original
runtime opt-infalse/UHD adapter. Idle lab stopped0, one image/data/volume kept;
package-only listener/catalog retired; four forwards/firewall rules and finite
awake/WSL leases released. No active debugger/test remains. STOCK021 native
scope is complete with explicit optional API limits. Original172 not powered;
user subsequently explicitly orders Intel investigation first, then AMD172;
there is no outstanding continuation approval question. No publication.

User continuation opens parent STOCK-020 after the separate STOCK-019 Mesa/
external-engine/fixed-HLS scope passed. Client-only changes cannot override
MIM's intentional server capability whitelist. Optional41 requires the exact
tested nine-patch driver SHA plus safe flags and live Intel card identity;
cache invalidates on those flags too. AMD/native/default refusals persist.
Canonical Linux/Windows wrappers compile with all four engines unchanged;
native controls and deterministic packages pass. Private catalog manager job
d1d3d796bfda4896a845794b6e8512e1 installed41 in the retained185 test lab.
Normal manager version0.1.42.20261210.1 reuses public42 Java/system bytes;
no publication or stock Core replacement. UHD installed diagnostic measures
6004.766/2066.076/2596.798kbps with same process/clean decode; Chromium/WebKit
runtime controls, advancing pictures/CC/seeks/EOF pass. Client packet/identity
observation and final Non-Pro/Arc acceptance/restoration remain active.
The first browser test failed only on an inaccessible test-script variable;
the first Android recovery ran past the short fixture's natural EOF. The
corrected test uses a separately authored180s fixture, preserving the original.
Both Intel installed rate diagnostics, both Chromium/WebKit consumers and Arc
Non-Pro pass their recorded runtime controls. UHD Non-Pro near-end175s seek
aborts the decoder; exact external production-shape reproduction also fails
on Arc. GDB reaches Intel libigd12dxva64 from d3d12_video_decoder_flush.
No general capability qualification is inferred from the earlier fixed/rate
passes.2026-12-12 default-off synchronization A/B: flag0 two SIGSEGV/three,
flag1 three/three complete; independent segment/clock verification and a
non-serializing resource-lifetime experiment are active. No installed driver
change from these trials; preserve all unique failure evidence.
Raw receipts: workspace stock-owner tmp/active/STOCK-020. User resumes AMD172
only after Mesa and new native/non-Mesa Intel185 qualification is finished.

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

## Stock-only cleanup and central raw storage (2026-12-09)

Raw captures/logs formerly under this project now resolve through workspace
`artifacts/results/STOCK-CLEANUP-001/CAPTURE_RELOCATIONS.jsonl` plus `PROJECT_FIRST_RELOCATIONS.jsonl`, or exact
retirement receipts. Ongoing evidence is under workspace
`artifacts/opensagetv-vibe-ffmpeg-mim/active/`; retired data is in root `deleteme/`.
Written task/results retain their original build, device, settings and scope;
relocation does not establish a new PASS. Source/settings/current interfaces
and canonical fixtures remain. Follow workspace `artifacts/README.md` and use
`scripts/workspace-artifacts.py`; older project-local capture paths below are
historical. Mesa/WSL investigations remain paused; no publication in cleanup.


## PUBLISH-002 release preparation,2026-12-09

User authorizes0.4.40 beta source/runtime publication and catalog dependencies.
Current native/static and deterministic package tests pass; existing qualified
engines are unchanged. Linux archive SHA6ec04c34c46f18534f3ba9fea85d3f350b381062e55dcae80b3ca89b8688d1c0,
Windows4f7c690c43968dafcdd22b70388e37f4ec4b23ae2f7bdda3c764a1337ef8fed1.
These identify release candidates, not proof of publication. Exact public head,
CI/assets/catalog results belong to Web PUBLISH-002. STOCK-016/017 remain held;
do not restart WSL work or infer new GPU qualification from source publication.

## MIM-WIN-004 — scoped complete2026-12-09

Scoped complete2026-12-09: native Windows172 first, then dedicated NVIDIA
WSL113; supported Non-Pro1259/Chromium/WebKit recorded/growing/source/audio/
caption/seek/pause and same-process packet-rate gates pass. Final native37/
Linux20 stock, current215 preferences, settings, exact tuner and exclusive WSL
ownership verify. Old unused image and finite awake lease retired; permanent
plan/WSL keeper preserved. D3D12/VAAPI failures and unexplained host/browser
observations remain non-PASS. No Core/Pro175/232/publication change.

Normal-manager42/provider41/MIM40/current Web were loaded through required
separate manager restarts; no accepted job replay. Retained9.2.17 enrollment,
not baked9.2.18 defaults, owns Linux protected hashes. Hardware profile uses
public CAS after installation. Actual NVDEC/filter/NVENC/CC and selected audio
are verified separately from encoder rate-control acknowledgements.
Native5988/1988/2499kbps and WSL growing5985/2014/5966kbps retain encoder PID/
start identity, continuous clocks and clean decode. All four Non-Pro and six
browser growing rows cross prior write heads with correct source/preroll.

The180s mirrored-port guard/240s service allowance passes the final idle
native-to-WSL handoff with zero automatic retries. Native SageTV stays Stopped/
Disabled; one healthy review004-gpucheck113 NVIDIA container remains. Permanent
CPU-idle workaround and authenticated SSH are unchanged. Tuner3 is restored;
owned disposable recording82214 is stopped/deleted through public APIs.

Source-frame A/V reference, explicit fresh-start clock, adaptive-test setup
and exact public-UI control binding corrections are test-oracle/tooling changes,
not new player fixes. Docker uses runc plus an exact NVIDIA DeviceRequest;
the runtime name alone is not the GPU-allocation oracle. Earlier host/discovery/
controller failures retain minimum evidence; successful independent rows are
not proof of their repair. GPU-check
CUDA14PASS/1UNSUPPORTED and D3D12 VAAPI6PASS/4FAIL/3UNSUPPORTED remain separate.
No physical iPhone or other-card/platform qualification is inferred.

See artifacts/results/MIM-WIN-004/RESULT.md; parent STOCK-015 retains exact builds,
QUALIFICATION.json, UNRESOLVED_OBSERVATIONS.json and recoverable RETIREMENT.json.
Android FRAME_TIMINGS.json and workspace PLAYBACK_TIMINGS.md preserve distinct
timing boundaries. No new APK/application code or publication in this batch.

## MIM-AMD-LINUX-001 — scoped complete2026-12-08

Normal-manager42.20261208.172625/MIM40, unchanged engine0e7015a6/INI21ebfff6,
stock40 checks and native RX5500/radeonsi/renderD129. Native packet output
6006/2018/5975kbps retains PID/start,2340frames/monotonic DTS/clean decode;
final installed40 diagnostic6002/2005/2486kbps/same process/decode also passes.
Ten moving-edge rows, all supported Non-Pro1259/browser consumers and actual
800kbps/native recovery/growing acceptance pass to recorded scope. MIM40 fixes
follow=1/input-ss silently replaying the start despite advancing clocks:
bounded existing-FFprobe keyframe bytes and matching primary/caption trim;
independent120/480s source matches within one frame. Both wrappers compile and
full MIM regression passes; Windows40 is NOT physically requalified. Final
stock/settings/tuner/idle restore and raw retirement pass. Explicit browser
cold-connect/unreproduced stall observations stay non-PASS, not a claimed fix.
See artifacts/results/MIM-AMD-LINUX-001/RESULT.md and parent STOCK-013 compact
evidence. No other GPU/platform, Pro, Core or publication inference.

### Historical native225 investigation (superseded by final result)

Stock225 RX5500 is renderD129, onboard Radeon128. Manager41/MIM38 loaded,
stock20 and original INI08f47b unchanged before typed129/VAAPI selection.
Hardware Test proves VAAPI MPEG2 decode/filter/encode/GA94 captions, but reports
selectedSoftware: actual64x64 preflight fails minimum128x128;320x180 passes.
Source39 corrects that geometry in MIM and Web. External actual same PID2330 /
start235950 outputs6006/2018/5975kbps,2340 frames, monotonic DTS and clean decode.
The diagnostic validation FFmpeg initially consumed Bash stdin; same original
output independently revalidated with -nostdin, no encoding replay. Native
profile is deliberately exact Mesa26.2.4/radeonsi/navi14/kernel7.0.0-44; other
cards/drivers retain fixed/switching fallback. Canonical portable39 installed
through manager41.20261208.124508; engine0e7015a6 unchanged. Actual settings
diagnostic130718Z measures6002.012→2005.419→2486.493kbps, same process/clean
decode. Browser131011Z native-rate/seek/CC and Non-Pro baseline four routes
pass; resumed native Android Media3 four-route rate/12-seek/A-V/CC/pause and
213 preference/site/power/idle restore now pass. Native GPU Auto/On/Off and
YADIF Web rows pass; delegates/audio/EOF/growing/fallback/remaining matrix pending.
The13:15UTC interrupted gate is cancellation/restoration evidence, not a
failure or rate PASS. Linux host OS guards/autologin are separate STOCK-014;
no driver package, Core or engine change is required for those OS fixes.
No Pro175/232/publication. Parent final preservation/cleanup remains pending.

## MIM-AMD-WSL-002 — scoped complete2026-12-08

Final manager110534/MIM38 portable3774d8d8, engine0e7015a6, exact RX5500/
Mesa26.2.4 WSL profile. External6056→1954→5986 and final installed5964→1995→2493
kbps prove actual native output/same encoder/clean decode. Full Non-Pro1259
Media3/legacy seeks and focused GSY, Chrome/WebKit native output/seek/CC,
portable-package smoke and site-Off pass. Cold metadata budget and future-owned
restart-memory handling have focused regression proof; historical clock rollback
remains candidate attribution, not an invented exact cause. Final112035Z Linux20,
112046Z native38/settings/capture/zero owners,112100Z finite awake release pass.
Permanent plan and WSL keeper remain; native service Stopped/Disabled. Existing
checker6PASS/4FAIL/3UNSUPPORTED is not relabeled all-GPU PASS. No Pro175/232/
Core/publication. See artifacts/results/MIM-AMD-WSL-002/RESULT.md/EVIDENCE.json/
PORTABILITY.json. No executable gate remains in this batch.

### Historical002 investigation (superseded by final result above)

Final portability review found native host-g++ wrapper9497d4c2 requires
GLIBC2.38. It is running successfully only in the commissioned Ubuntu WSL
container, not a native Linux/older-Unraid certification. Identical source is
now rebuilt with the canonical Linux cross-toolchain as3774d8d87ab1bad006279ef566fd336ce5473f0895d4634a32d78c4a83beb8d8,
highest required GLIBC2.25. Real canonical Push protocol tests,11 actual-wrapper
argument guards and deterministic packaging/too-new-ABI/non-ELF negatives pass.
Archive9eb908a99b6da9fdc6c2a82c707ffd953d854c2cd80ef29a16156fa6aeaef54f
is unpublished. Finish current1259 delegate rate rows, then normal-manager
wrapper-only portable update6, affected HLS/Push one-seek/pause/profile smoke,
installed settings output and both Web167 runtime consumers. Do not repeat
the unchanged-source full player matrix; keep its exact prior9497 provenance.

Non-Pro1257 HLS passes three seeks and same-encoder native rate changes.
Push's third public seek125000 fails: wrapper5634 exits78 before creating an
encoder; client correctly reports UnrecognizedInputFormatException on empty
output. The preceding wrapper5579 exits137 on the authoritative seek stop,
not a VAAPI GPU failure. Current logs show the WSL wall clock moving backward;
PushRateBridge rejects otherwise valid restart-memory when updated>now.
That exact branch was not logged and the closed profile retired its memory,
so clock rollback is a candidate cause, not proven historical attribution.
Candidate treats valid future-dated memory as stale at min(seed,safe), retaining
all owner/source/file/format/rate guards, and adds a pre-child refusal diagnostic.
The stock Push restart memory is server-owned and not visible/repairable through
the existing client protocol; a client-only parser retry cannot create missing
encoder output. This bounded optional-wrapper fix leaves stock Core untouched.
Future-memory regression tests pass; manager update and affected gates pending.

## MIM-AMD-WIN-002 — scoped complete2026-12-08

Final manager0.1.39.20261208.005516/MIM37 engine85cc37b9 qualifies native
AMF properties plus actual output, exact owner/progress ACK and forced IDR.
Eight Non-Pro1255 HLS/Push rows, real800kbps250→300 recovery, site-Off and
Chromium/WebKit750→900 measured same-process output pass. Direct compatible
D3D11 scaler H264/HEVC passes34.75/34.79dB same-decoder reference; optional
AMF VPP remains below28dB and is not a qualified production route. Independent
MPEG2 chroma/decoder and native D3D12/VAOn12/deinterlace limits remain explicit.
011802Z final audit passes stock38/original INI/optional hashes/boot/plan/zero
Windows workers. Native is Stopped/Disabled, original WSL keeper restored.
MIM-AMD-WSL-002 owns the separate Docker experiment, not an inferred VAAPI fix.
See artifacts/results/MIM-AMD-WIN-002/RESULT.md for evidence and custody.
No Pro175/232, stock Core or publication change.

### Historical002 feasibility checkpoint (superseded by final result)

Native AMF context-only rate changes were ineffective because upstream AMF
sets native target/peak at initialization, not on AVCodecContext mutation.
Clients already send owned targets and cannot invoke server AMF properties;
this proven engine-owned gap requires an optional runtime/plugin correction,
not Core or client clocks. Candidate000ddf21 external same-process H264
5612/2046/5580kbps and HEVC5627/2021/5666kbps pass6→2→6, packet/DTS and clean
decode. These are feasibility results, NOT installed consumer qualification.
Normal-manager native0.1.39.20261207.230355/MIM37 and engineEFA3F7F1 are loaded.
Explicit engine capability, CBR/forced-IDR and property+produced-progress ACKs
pass native settings self-test6115/1996/2481kbps. The initial Web runtime
attempt exposed non-IDR forced I-frames; explicit AMF forced_idr=1 corrects
publication without changing geometry/cadence or client clocks. Chrome/WebKit
WEB-166 both pass750→900 with independently measured packets, same child
identity, advancing pictures and seek. Android042 is now running on1255.
Native Hardware Test AMF decode/filter/encode/pipeline/original-video CC pass;
the exact D3D11 correction requires single render-target output textures and
explicit NV12, default remains untouched. GPU deinterlace is NOT certified.
Native Running/Manual, WSL stopped/keeper Disabled for exclusive tests; finite
SYSTEM Vibe-AMD176-Native002-Awake task is active. Stock Core remains protected;
live INI is borrowed only through normal public plugin controls and restored
by each consumer. Final host/stock/settings restoration remains open.
Raw current evidence: artifacts/active/MIM-AMD-WIN-002/. No publication.

## Current RX5500 qualification - SCOPED COMPLETE2026-12-07

MIM-AMD-WIN-001 native first and MIM-AMD-WSL-001/STOCK-012 are scoped complete.
Normal-manager native35/Linux36 preserve engine/INI/Core; Linux1925 wrapper
eca85d25 only CPU-scales recognized WSL H264 encode-only resize defaults before
NV12 upload, avoiding proven Mesa SIGSEGV. Custom/no-scale/full-GPU/native Linux/
Unraid/other backends stay unchanged. Native/static/both-wrapper, actual scaled
Off/Auto/On, Fixed/Direct/HLS/nine seeks, real800kbps recovery and final D1
true-growing/three seeks/new-write-head/HDMI pass. Android041 separately fixes
caption ownership; all four final1255 quality delegates pass. Original-video
tap is required because old/no-scale and new outputs both lack embedded CC.
Final213141Z stock20/native38/runtime/INI/WAR/tuner/zero owners verify; owned
awake task released213308Z, permanent plan remains. Native Disabled, AMD-only
Docker enabled, keeper Running. WSL6P/4F/3U and no applied in-place reduction
remain explicit; no universal GPU PASS/Pro175/232/publication. Results in
artifacts/results/MIM-AMD-WIN-001, MIM-AMD-WSL-001 and parent STOCK-012 retain
compact evidence/retirement mapping. No current-batch gate remains.

## Historical MIM-AMD-WSL-001 diagnosis (superseded above)

Stock Windows176 WSL provider1845/MIM32, Software decode settings already Off
for GPU decode. Real Non-Pro800kbps startup184631Z returns502 before any media.
Exact185029Z log: `yadif=deint=interlaced,format=nv12,hwupload,scale_vaapi=w=720:h=404,ccrepack`,
Mesa child19343 exits139/SIGSEGV. This is the VPP failure independently seen
by GPU-check, not bandwidth/decoder failure. Default scaled VAAPI encode-only
chain must CPU-scale before upload on WSL/d3d12, like the working Web path.
Client has no server-filter-placement request; ignoring requested resolution
is not an acceptable client fix. Native Linux/full-GPU/explicit custom templates,
engines/INI/Core stay unchanged. New task precedes affected remote/scaled/fixed/
growing gates; completed unaffected recorded/native/browser rows retain scope.
MIM36 now CPU-scales only recognized default H264 software-decode templates
on WSL/d3d12, before NV12 upload. No-scale/custom/full-GPU/native Linux/Unraid/
other backend paths remain. Both wrappers compile; all four engines unchanged.
Full native mapping/teardown/probe/caption/control/EOF suite and static validation
pass. Standalone192412Z Off/Auto/On720x404/30000:1001 output has89 frames each
and strict clean decode. Embedded-caption assertion is correctly rejected by
the unchanged old no-scale control too: source148 CC frames, old and candidate0.
This existing driver limitation requires the qualified original-video tap;
actual resized consumer CC remains required, not an inline-caption PASS.
Normal manager192919Z job5101b927 installs Linux provider1925/MIM36 SHAeca85d25,
all20 stock/JARs/engines/live INI/root launcher/Web WAR unchanged. Only the
test-container owning service restarts, final0 owners; no host reboot.
Retest real800kbps/scaled/fixed/growing paths next, preserve prior unaffected
recorded/native/browser evidence. Original failures stay retained.
Parent STOCK-012 remains active; no publication or Windows36 installation.

## Historical native AMD176 completion record

Native first prerequisite is complete. Four Non-Pro growing routes/12 seeks
and six Chrome/WebKit presented-write-head rows pass.152535Z independent
stock38/runtime/INI/settings/zero owners and exact tuner release verify;
only disposable owned122214 is deleted. Unsupported/failing APIs and actual
unchanged in-place rates remain explicit. Owned finite awake lease transfers
to continuing STOCK-012; permanent CPU-idle plan is preserved. Native service
is now Stopped/Disabled after guarded152755Z cutover, WSL keeper restored;
AMD Docker output is not yet qualified. See
[native result](../../workspace/opensagetv-vibe-ffmpeg-mim/output/results/MIM-AMD-WIN-001/RESULT.md). Prior chronology
below is evidence, not remaining native work.

Enrolled former226 now uses USB NIC176/RX5500; native provider1000/MIM.35/
Web1006 are normally installed, stock38 and real engines unchanged. Current
AMF decode uses D3D11VA; deinterlace/scale CPU bridges are reported Software,
not full-GPU filters. Standalone actual output/rates/pixels and Non-Pro recorded
routes/delegates/ordinary/provider-absent/source/audio/HDMI gates are retained
in artifacts/active/MIM-AMD-WIN-001/PROGRESS.md. Browser Auto/Off/YADIF/BWDIF
and six audio routes pass. Real800kbps/+150ms native Chrome144106Z/WebKit
145205Z stabilize400, retain across three seeks and recover500 after capacity
returns. Original Chrome150s timeout and WebKit runner139 are retained, not
retroactive passes or proven production fixes. Delayed Python stack dump is
now test-only opt-in after invalid frames at its120s trigger; exact crash cause
unproven. Site opt-in restored and final0 owners independently verified.
Next: Non-Pro real cap, true native growing consumers/final restoration, then
STOCK-012 guarded exclusive WSL cutover. Docker profile/strict aliases are only
prepared; no AMD Docker output claim yet. Keeper temporarily Disabled; owned
awake expiry15:45:54Z; permanent CPU-idle plan remains. Do not replay old
ambiguous native Seek/installation or touch175 tuners0-2/stock files/Pro.

## Current native185 Intel qualification - SCOPED COMPLETE2026-12-07

MIM-INTEL-WIN-001 now has pre/post-driver native evidence. Signed Arc9175/
UHD7095 correct full QSV MPEG2 pipelines and Arc D3D12 H264/HEVC encoding.
Old-driver failures remain historical; current VAOn12 deinterlace crashes,
absent VAOn12 MPEG2 profiles, UHD AV1 encoding and HEVC reset limits stay explicit.
Current moving-edge pixels pass both cards' QSV and D3D12 modes. Old static
ID-band "Default/Custom fail" interpretation is invalid: CPU BWDIF/x264 gives
the same pattern. New024912Z progressive0.5px/woven2.5px controls and all
actual deinterlacers0.5px resolve that oracle error, not a driver patch.
UHD H2646→2→6Mbps passes,
not production Windows QSV runtime control. Provider.38/MIM.33/Web0210 are
normally installed with stock36/INI/engines preserved. Java11 corrects the
public PID gap. Full Chromium/WebKit HTTP/HLS and WebKit/native Chrome158 WS
pass affected captions/seeks/pause/EOF/protocol; unified Chrome153 intermittent
cold pre101 WS fallback remains unresolved, not pure WS PASS.
Actual stale Nov24 job1192 is now csrss.exe: MIM.33 creation-identity fix is
installed through the normal manager and loaded, with metadata/process untouched.
Official side-by-side Java11 is loaded; Java8/registry export/rollback retained.
Second outage is proven idle sleep; SYSTEM awake task survives independent
SSH reconnect; later renewal PID10820/expiry06:54:37Z is independently verified.
Earlier release uncertainty after host loss is resolved by independent sleep/
process evidence and final task removal; see results/MIM-INTEL-WIN-001/SESSION_STATE.md.
36 Core files/engines match. Public restore adds only an absent/default-false
INI line (exact original reconstruction proof), no other settings change.
Provider pipe-drain correction is manager-loaded and
HardwareTest f0aea98c2382487d9f9af911ed66b534 completes with QSV stages.
Positive-only reboot qualifies both adapters' file/raw output, Arc BWDIF/AV1/
D3D12HEVC. Both H264 same-process external rates pass, HEVC reset fails(-14).
Non-Pro1251 GFX-003 corrects stale persistent glyph atlases after Java11;
both actual renderers show clear captions and preserve213 settings/power.
All039 delegates and seven ordinary routes now pass; actual HDMI audio proves
selected1000/440Hz across HLS/HTTP/WS. Browser Off/BWDIF and YADIF software
filter paths pass except the distinct unified Chrome153 pre-handshake WS
fallback. Five browser audio rows pass20 actual encoded-tone samples; this
is not an acoustic/iPhone claim. Browser adaptation, actual STV audio/EOF and
absent-provider Push/Pull/Copy now pass available recorded scope. Actual
live/growing passes on approved tuner3 recording129697:074211Z four
Non-Pro routes/12 seeks, six successful Chromium/WebKit growing rows and exact
UHD770/QSV browser pipeline identity. Older Chromium153 WS seek fallback stays
failed.080108Z setup/tuner/zero-owner,080112Z stock36/engine and080238Z owned
task/power-plan restoration pass; only the disposable owned test recording is
removed. Recovery/final boot remains00:57:24Z: idle sleep/hibernate, not a new
reboot/crash. Both owned scheduled tasks are absent; user PowerToys unchanged.
Detailed final state and consumer metrics are in results/MIM-INTEL-WIN-001.
Parents/dependencies move to completion ledgers/order657. No next executable
gate, repeated completed matrix or unsupported capability reclassified PASS.
No226 wake, Pro/175/232
change or fabricated all-path PASS.
[Current evidence/next steps](artifacts/active/MIM-INTEL-WIN-001/PROGRESS.md).

## Current Windows226 disposition — scoped complete2026-12-06

MIM-WSL-003, MIM-WSL-001, MIM-WIN-003 are complete to the available native/WSL RTX2060 scope.
Final WSL `review004-gpucheck111` is healthy; native service is preserved
Stopped/Disabled. Non-Pro1250 and actual Chrome/WebKit affected acceptance,
stock fallback and restoration pass. Checker1.1.1 records14P/1U NVENC and
6P/4F/3U WSL VAAPI; these failures/unsupported features are NOT fixed or PASS.
Native D3D12VA MPEG2 hardware frames do not imply WSL Mesa profile support.
Host network cause remains unknown; no Core/Pro175/232/release change.
[Final result](../opensagetv-vibe-container/artifacts/results/STOCK-011/RESULT.md)
owns final state, consumer metrics and recoverable raw-evidence retirement.

Earlier dated pending/checkpoint notes below are historical observations;
the final result and task ledger supersede their current-status wording.

## Current WSL qualification: installed0.4.32, parent still active

Normal-manager1800 installs MIM66cc80c0/providerc63b00ab with unchanged four
engines/stock20; final build/package/native tests pass. WSL/d3d12 VAAPI alone
uses320x180 preflight and implicit refs1 with zero B-frames. Explicit callers,
other codecs and native Linux/Unraid behavior remain unchanged. Installed
guarded MPEG2-to-H264 output strictly decodes. This driver's MPEG2 VAAPI decode
and GPU filtering are not qualified; native NVDEC/NVENC is separate working
full-GPU video. Software decode/filter plus VAAPI encode is an explicit fallback,
not full-GPU certification or general Intel/VAAPI MPEG2 limitation.

Non-Pro1249 encode-only HLS6082ms/Push4204ms/HTTP4242ms and all three seeks
per row pass with captions; HLS HDMI witness is readable. Stock Push requires
the existing public global backend pin, not owned-Direct's per-client setting.
The pinned Push test passes and backend restores to NVENC161854Z. VAAPI WS
starts4177ms/first seek4333ms, then seek135s receives no bytes and the entire
host loses ping/SSH/MCP around1626Z. Cause UNKNOWN; do not blame VAAPI, close
the WS row or claim a new bugcheck. Android213 preferences/power restore;
server cleanup, owned-decode=false -> originaltrue and overlay removal still
require recovered access. User is not near the PC. One prior Wake-on-LAN and
read-only retries do not restore it; no blind restart/installer replay.

Web1650 real-hardware-frame probing passed full local validation; current1710
adds the browser-only pinned-vendor teardown fix, targeted real-frame/browser/
package checks PASS. Neither candidate is installed. The old decode probe exits0 after Software fallback; forced
VAAPI frames fail218. Installed Web1620 must not be recorded as hardware MPEG2
decode PASS. Continue affected actual consumers and restoration only after
host recovery/event inspection. Earlier dated WSL notes below are historical.

MIM-WSL-002 qualified growing Push opt-in: normal manager1530 installs0.4.30/
c701b43b on stock226; engines/provider/live INI/stock20 unchanged. Only Linux
local stock-controlled sources with explicit existing growing-GPU opt-in AND
actual compressed-video caption-tap claim can now use NVDEC. Missing/off/
unclaimed/native-Windows guards and full native tests pass; both wrappers build.
Before0.4.29 growing Push is NVENC/software decode despite opt-in. After0.4.30
actual Non-Pro1248 source70217 NVDEC/NVENC/activeFiletrue/claimed31920, decoded
A/V and three seeks pass. Verified HDMI shows Meet the Press and readable CC;
2560 tap packets/2817 wire events at final witness,213 preferences/power restore.
First post-fix row passes A/V/seeks but cleanup prematurely stops waiting for
the last UI because one owned recording is active; harness corrected, repeat
151103Z is PASS while honestly retaining recordingCount1/safeToRestartfalse.
Then exact owned job stop and tuner3 release151539Z prove actual0/0/0. No
Linux growing runtime-rate claim (still separate unsupported Push source gate),
native-Windows behavior change, engine update,175/232/Pro or publication.
Parent STOCK-011 retains active raw comparison evidence until its matrix ends.

MIM-WSL-001 ACTIVE: actual Non-Pro038 fails before decoded output (HTTP502),
while both Web engines pass full-GPU HLS. Bounded external Direct-directory
observer captures requested_encoder_unavailable; Auto's Linux heuristic
requires native NVIDIA nodes absent in WSL despite working CUDA through dxg.
Development0.4.29 adds a strict WSL2/dxg candidate gate shared by Auto and
capability reporting; actual encode preflight remains mandatory. VAAPI also
requires an actual render character node. Native vendor/explicit policies
remain unchanged. Unit/native tests and both wrappers pass; engines unchanged.
Linux wrapper28d4d546 / Windowsfba39ea8 are not installed/physical qualification.
See Android active/TRANSPORT-038 observer
20261206T131515Z-direct-startup-observer.json and parent STOCK-011.

Current2026-12-06 **MIM-WIN-003 ACTIVE**: user requires finishing the exclusions
from002. External Windows HEVC/growing-input proof precedes consumer expansion
and investigation of the two retained intermittent observations. Windows226 is
under user-reported Windows Update/reboots; do not reuse prior idle proof or
interrupt servicing. Non-Pro25/AFTMM is ADB-authorized. Prior002
evidence remains valid only to its recorded scope. Stock Core/engine bytes and
user settings remain protected; no publication authority is inferred.

20261206 follow-up: real borrowed tuner3 broadcast/Non-Pro Push plays A/V/CC
with caption-safe software decode/NVENC (not a full-GPU claim). A valid1400kbps
test request shortly after automatic1900kbps recovery never reaches the native
engine; Java moves to producer-unavailable. Native code removes the mailbox
before testing its15s cooldown. Deterministic new queued-request test fails
on0.4.27;0.4.28 retains one valid owned request until cooldown, with stale/
duplicate/generation/rate guards unchanged. Client cannot know native cooldown
or restore a consumed plugin mailbox through stock playback protocol; this
bounded plugin-owned fix is required, not a Core workaround. Both wrappers/
native guards pass; manager045854 installs0.4.28 and preserves stock/engines/INI.
Post-fix fresh broadcast051529Z PASS1000->750->900 same encoder plus CC/A/V,
10s/25s stock seeks and pause/resume. External installed growing-startup052432Z
PASS. Reboot-interrupted multi-segment SNL seek failed landing; unclassified,
not a proven correction. Tuner3 removed/214 preferences/site false/power restore.
Final audit observed native activeJobs despite zero encoder process; inspect
exact PID/generation on return, do not call it a proven live leak. Host226 then
loses networking0527Z; user confirms and reboots. No agent reboot/network change.
Final browser/audit/restoration acceptance remains open.050125Z UI helper failed at initial MCP discovery BEFORE checkpoint/site
mutation; this is interrupted testing, not a restore failure or playback PASS.
Earlier failed experiments include a missing test Python dependency, Windows
path/. normalization, and an invalid >25% recovery request; distinguish those
tooling/guard failures from the valid native queue loss. WSL setup independent.

Current2026-12-06 **MIM-WIN-002 scoped COMPLETE**. Windows226/RTX2060/
NVIDIA610.88 normal-manager021627/MIM0.4.26 passes actual same-encoder native
5984/1999/5979kbps, MIM-owned mailbox5988/1990/2507, PTS/DTS/full decode and
two-owner forced-stop/liveness/isolation proof. Windows H264 NVENC revisions,
atomic replacement and kernel-owned alive marker qualify; Windows QSV/HEVC
in-place/live Push remain outside scope. Both wrappers build, all four engines
unchanged. Installed settings6010/2006/2503, Non-Pro HLS/stock Push and actual
Chrome/WebKit HLS controls/CC/seek/source/EOF pass; fixed-rate Push and automatic
HLS1000->1250 recovery also pass. Shared provider cache fixes cold negotiation.
Stock36/fallback/engines/INI and zero jobs-users audit pass;214 preferences,
site false/power and pcuser storage/guide retained. Results/MIM-WIN-002 plus
provider/Web160/Android036 preserve exact scope, fixture/oracle corrections
and unproven observations. No Pro/175/232 update or publication. Raw completed
evidence retires recoverably; no remaining executable task in this batch.

Current2026-12-05 MIM-NVENC-003 scoped COMPLETE: growing H2645985/2011/5979,
four independent720p60 encoders and external HEVC6010/1992/5993kbps retain
PID/start/clean60s output/decode. Actual browsers under six-encoder load and
Non-Pro HLS/Push concurrent/rate/recovery gates pass. Client loaders own the
outage fixes; no MIM/provider/engine/INI/Core change. Final stock20/exact
hashes/healthy/zero jobs-clients-recordings/site false verifies. See results/
MIM-NVENC-003, Web158/Android034. Growing input is not a new tuner session;
HEVC feasibility is not adaptive client negotiation. No Pro175/232/Windows/
other GPU/phone/release. Raw corrected evidence retires recoverably.

Current2026-12-05 MIM-NVENC-002 is scoped COMPLETE. Linux H264 RTX2060 external
6→2→6Mbps yields5989/1996/6018kbps with same encoder PID/startTicks,60s clean
decode; installed settings diagnostic6043/2008/2515kbps passes.0.4.25 native
and provider exact avg+max/output confirmation, QSV/negative/local gates and
actual Web157/Android033 HLS/Push down/up/A-V/captions/seeks pass. Final normal
manager225083701, stock20/engines/INIs/idle and restored settings verify.
No Pro/175/232/Windows/live/all-card/HEVC/publication claim; native RC reset/IDR
is not process restart. Every new GPU must repeat active-rate qualification.
See artifacts/results/MIM-NVENC-002/RESULT.md, QUALIFICATION and retirement map.
This supersedes only earlier NVENC in-place exclusions, not unrelated limits.

Current2026-12-05 MIM-DEINT-001 / STOCK-009: actual installed225 legacy
`-deinterlace` conversion produces16/16 woven field-ID frames versus0/16 with
explicit YADIF. Core requests correctly; no client-only repair can restore the
flag consumed by this translator.0.4.24 applies existing software templates
for mapped software-frame NVENC/software only, preserving Off/explicit caller
filters/Copy/native/full-GPU paths. Final53 guards/full native/real-media/init/
packages/both wrappers pass;69bac27c/Aeec5891 preserve four engines. Actual
normal-manager225034317 preserves stock20/engines/INI/Java. Eight installed
pixel cases and Non-Pro classic controls/three seeks/HDMI/CEA/audio pass.
The actual installed active-file branch also passes: uniquely owned growing
input fed88 chunks, software decode/NVENC/activeFile=true,0/16 woven output,
finite exit0 and temporary input cleanup. No tuner or configuration mutation.
ACTIVE_FILE_QUALIFICATION.json retains its exact argv/job/pixels; the8.55s
first output is deliberately paced fixture/probe time, not client latency.
Scoped COMPLETE: artifacts/results/MIM-DEINT-001/RESULT.md and QUALIFICATION.
No Core/engine/INI replacement, Pro/175/232 install or publication. A prior
classic landing-window failure is retained as unproven, not claimed fixed.

Current 2026-12-04 MIM-NVENC-001 / parent STOCK-008: newly commissioned .225 RTX
2060 first failed because the old 580 host driver exposed NVENC13.0 while the
unchanged engine requires13.1. Host upgraded through Ubuntu signed headless
620 packages and rebooted, with no .175/.232 changes. Actual 320x180 encode now
passes; the old MIM64x64 probe falsely rejected minimum dimensions. Narrow
NVENC-only320x180 correction, argv/cache negatives, full native suite and both
wrapper/runtime packages pass. Normal-manager225213235 loads0.4.23; actual
H.264/HEVC/full-GPU, Non-Pro/both host browsers and real constrained adaptation
pass their recorded scopes. Linux wrapper3aebea00/Windows1aa36d3b preserve all
four engines and live INI. Explicit Software and isolated no-GPU Auto fallback
decode real output; pinned unavailable hardware intentionally refuses. Parent
STOCK-008 final guide/live/restoration now passes; MIM-NVENC-001 is scoped
COMPLETE2026-12-05UTC. Existing normal plugin setting qualifies live HLS NVDEC/
NVENC on225; live Push keeps caption-safe software decode/NVENC. No global
default change. See artifacts/results/MIM-NVENC-001/RESULT.md and parent final
audit. No Windows GPU/Pascal/in-place NVENC claim;0.4.23 remains development
only, stock Core unchanged and no publication.

## Current2026-12-02 - MIM-PUSH-AUDIO-001 scoped complete

Native1780876e (Windows build9d32f322) applies the optional exact-authorized,
source-bound primary audio selector, preserving optional0:s?/video/sidecar
maps. Real testing found the initial two-map-only check rejected our own TS
subtitle-preservation map; exact-layout and extra-map refusal regressions now
pass, as do full native/duplex/control and deterministic runtime packages.
All four qualified FFmpeg/probe engines are unchanged. Normal-manager232092800
and Non-Pro1222 actual STV/HDMI440Hz/seek retention/source reset/disabled fallback
pass with20stock/INI preserved. Details: sibling Android
artifacts/results/AUDIO-008/. No Windows runtime or publication claim.

## Current2026-12-02 - START-003/SEEK-003/SEEK-004 scoped complete

Android024/025/026/both orders604 complete their external experiment/affected
consumer scope. Non-Pro1217 exact same-clock startup/audio callbacks distinguish
first picture1.24-1.53s from verifier3.2-4.3s. Native11264 caption5ms/rewrite12ms,
input/output header290/534ms; headers not bytes, no further safe wait proven.
Installed wrapperfd30c2cf/provider013600, stock20/engines/INI unchanged, idle0.

Current004worker14045d7d retains pinned9source/decoder/encoder across active
seeks, explicit keyframe/header queue and optional full-GPU decode/VPP/encode.
CPU keyframe warm bytes248-275ms vs3s1051-1096ms; full-GPU161-175ms (not Android
frame times). Source fps supplied to QSV; exact rational filtered-PTS caption
mapping passes360 byte-for-byte A53 payloads and source cadence. Field-motion
MAE0.540554 vsOff1.279824; exact source EOF28frames, selected1000/440Hz AAC,
blocked cancel20-31ms, two independent GPU owners5008ms overlap and custody
cleanup pass. GOP15/60/120/local pixels/source/refusal/parent-loss gates pass.
Unknown process inspection preserves scratch/fails cleanup rather than deleting.

Four real Non-Pro stock Pull/Hardware consumers of independent GPU output files
pass forward/back/Pause/Play plus HDMI picture/rolling CC. Producerf8e6515e is
the same media logic; final14045d7d only adds diagnostic exit messages. Files
removed,210preferences/captions/power restored. No worker/plugin install/restart/
Pro/publication. Keep current004worker, baseline002 and shared pinned002 library
tree as build inputs; corrected/raw completed gates retired with Android024
RETIREMENT.json. Results in artifacts/results/MIM-START-003/MIM-SEEK-003/004.

Production persistent integration remains UNQUALIFIED: plugin custody/profile/
adaptation and actual persistent-session transitions are not supplied by these
external tests. One CPU/QSV comparison exit before ACK is unproven, not fixed
or counted PASS. Next8+24epochs pass; minimal unique failure evidence remains
in artifacts/active/MIM-SEEK-003/compare-final-keyframes/. Do not repeat passing
matrices hoping to prove an intermittent failure absent or orphan stock children.
New builds use MIM_EXPERIMENT_TASK=MIM-SEEK-003/004, not baseline002 overwrite.

### Previous pinned-worker study (002)

MIM-SEEK-002 uses captured pinned9.0.1/cross-toolchain libraries, selected AAC,
per-epoch loopback TCP, same video encoder/decoder across active seeks, A53 and
old delayed-packet discard. Local real decode/spectral/clock/concurrency/
malformed/changed-source/cancellation/parent-loss/EOF tests pass; CPU bwdif
field-motion pixel oracle passes. Real stock232QSV eight1080i TCP epochs and
independent owned-worker/stock20/idle cleanup pass. No packages installed.
Current worker56693dc7, selectedAACper-epoch (not one permanent AAC encoder).
Natural EOF drains/releases; QSV cannot be represented as resumable after NULL
drain. Caught command/preroll/reference-oracle failures are corrected/retested.

**Production NO_GO**: software decode/CPU bwdif warm bytes1.04-1.31s are not a
win over current~0.7-0.9s GPU consumer frames. Full GPU/policy/plugin custody/
actual persistent-consumer transitions remain absent/unqualified, so no route
integration, install, advertisement or changed defaults. Stock child lifecycle
must never be bypassed by an orphan encoder. See artifacts/results/MIM-SEEK-002/.
Source/reproduction: code/mim/experiments/README.md. Preserve current pinned
library tree/worker as build inputs; corrected/redundant raw runs retire.

MIM-START-002 completes bounded startup investigation: proven repeated work is
provider30s capability expiry, now fixed by STARTUP-CACHE-001. Native metadata
cache refused without completed-writer truth; growing/stock behavior unchanged.
Current installed wrapperfd30c2cf unchanged, provider232013600/JAR835f5ab0,
stock20/engine/INI/sitefalse and final idle audits pass. Non-Pro1215 affected
consumer evidence is Android021/022; no Pro/Windows runtime/publication claim.

### Previous abandoned Push / external001 scope

MIM-PUSH-STOP-001 advertises Linux revision1 and consumes a private optional
profile flag. Only abandoned isolated completed-regular-file encoding stdout
is force-terminated/reaped; normal EOF/STOP/raw/active/Direct/DVD/conversion/
directory input remains graceful. Eight fake-child/descendant/unrelated-process
cases, both wrapper builds, full native/real-media/provider suites and runtime
packaging pass. Current Linuxfd30c2cf/Windows-compile92cc805d preserve four
engine bytes. Normal-manager stock232003523/JARaae2c90d readback verifies20
stock files and unchanged authoritative INI. Native startup-phase logs bound
reservation/rewrite/first observed input/output header work; not byte/frame time.
Current Non-Pro1214 Exo/GSY, GPU encode/decode, CEA/audio/seek/pause/real EOF/new
Watch and host Chrome/WebKit HLS controls pass. Final activity/jobs/processes/
sessions0/sitefalse verify. Android017 compact result retains all timings/outliers.

MIM-SEEK-001 external libav8 prototype retains one opened decoder and QSV
encoder, software source decode/copied AC3, independent keyframed TS epochs.
357.818vs504.720ms first-packet median,12independent decodes and7negative cases
pass. Initial TS seek target error is caught/corrected with bounded preroll.
Stock232 run uses exact disposable scratch/private libraries, removed in finally;
no installed server packages/restart/stock changes. **Production NO_GO**: this
does not qualify pinned9/continuous mux/socket/selected AAC/caption presentation/
backpressure/concurrency. No hidden orphan worker or new persistent route.
Canonical source: code/mim/experiments/README.md; compact result:
artifacts/results/MIM-SEEK-001/QUALIFICATION.json. Owned raw artifacts retire
recoverably with Android017 retirement receipt; fixtures/source/current outputs
remain. No Pro/Windows runtime/physical VPN/publication claim.

### Previously qualified cache/QSV/Push-start dependencies (2026-12-01)

MIM-CACHE-001, MIM-QSV-002 and MIM-PUSH-START-001 are ledger-complete to their
recorded scopes. Current0.4.22 Linux wrapper0ccb7e68 and Windows0bd9c381 compile;
full native tests pass. Stock232 normal manager210427/JAR05d665f4 loads the exact
Linux wrapper; protected20, four engines and live INI remain unchanged.

Positive preflight identity includes actual engine/stamp/backend/encoder/render
device, with no age expiry. Classified initialization failure invalidates only
its positive marker even when quarantine is disabled; the next eligible owned
attempt freshly probes under existing policy. No blind replay of exposed
Push/raw/DVD bytes or induced physical GPU-reset certification.

QSV SDK BitrateLimit was clamping Source1080 requested550 to2146kbps. The bounded
owned Linux H264/B0/CBR path now measures steady250/550/1000/4000 targets at
288.8/566.8/997.3/4055.3 actual video kbps. Preserve dimensions/FPS and distinguish
startup/audio/mux overhead and visible low-rate quality loss from target ACK.
Android Source800/150ms HLS and both host Web engines pass independent consumer
rows. Push primary-output option ordering is corrected; actual Media3/legacy
SDK1000 startup,250 seek retention,300 recovery and new-source1000 reset pass.

Android009/015/016 client caption/EOF custody and final comparison now pass to
their recorded scopes, not another native/Core change. See their compact
results; unsafe post-terminal reconnect is explicitly not adopted.
No Windows runtime, physical VPN, Pro/all-vendor or publication claim.

## Current2026-12-01 UTC - TRANSPORT-005 affected scope complete

Linux3c199975/Windowsea0685e6 wrappers/full native suite pass; four engines
unchanged. Existing claimed original-video caption tap enables qualified Linux
GPU decode/filter/encode. Negotiated pushCaptionWaitRevision1/public-profile
hint permits at most2s for replacement reservation, correcting reproduced stock
replacement-before-FLUSH; old callers gain no wait, actual claim remains required.
Manager232 provider68d59fdb/native readback,20stock files unchanged, Android1197
Non-Pro three Push GPU/caption/seek rows plus HLS/HDMI pass.211prefs/CC/power/
sitefalse restored, final activity/provider0. Requested Pro APK installed;
full settings checksum preservation unqualified during overlapping activity,
newer175 viewing left intact. No175 server change/publication/Windows runtime/
live/WAN/all-vendor claim. See artifacts/results/TRANSPORT-005/RESULT.md.

## Current 2026-11-28 UTC - TRANSPORT-003 scoped complete

Optional exact-generation Push runtime control builds for both wrappers:
Linuxc388c208, Windows4a54de89; four FFmpeg/probe engines unchanged. Native full
suite and generation/rate/reset/progress/cooldown/fail-closed contracts pass,
including exact owned-file cleanup and foreign-content/symlink preservation.
Linux wrapper is manager-installed on unchanged stock232 with provider20dbbfc5.
Provider restores stock -ac2 after initial AAC PCE failure. Six affected Non-Pro
Android1195 rows pass. Generation510-2732344891 changes target4000/3000/3750
without restart and produces4357/3310/4081kbps muxed windows (includes audio/TS).
Sitefalse/211prefs/power restored, stock20 unchanged, final activity/producer/
authorization0. See compact TRANSPORT-003 result and linked Android validation.
Scope is Linux H.264 QSV completed-file; Windows build is not runtime proof,
and no live/raw-pipe/WAN/all-vendor claim is made. No Pro/175/Windows
mutation, Core substitution, commit or publication for this development work.

## Current2026-11-26 - PUBLISH-001 runtime publication

User explicitly authorizes related releases. Current native/static gates pass;
deterministic Linux0.4.20 archive7addbdea and Windows0.4.20 archive3e6269b2
are regenerated from current wrapper outputs, not stale development archives.
Publish only after serial repository CI succeeds, before FFmpeg plugin36.
Keep all existing physical/vendor/Windows in-place limitations explicit.

## Current2026-11-26 - SETTINGS-005 affected scope complete

Private owned-Direct encode flag -sagetvhardwarebackend is validated/consumed,
stored only in memory and never silently falls through on an unavailable pin.
Auto/legacy callers unchanged. Advertise hardwareBackendRevision1; Linux/
Windows targets refuse VideoToolbox. Linux1e3eddf6/Windows96788bb4 wrappers
build with four unchanged engines. Native mapping/18pin/10caption/9QSV/rawEOF/
duplex/owned-stop/policy guards pass. Normal plugin manager232 installs native
and matching Java, guarded stock20 unchanged. Actual provider QSV/VAAPI Legacy/
responsive12output/seek/quality-prepare rows decode cleanly and preserve pins;
INI/engines unchanged, final sessions0. Android115/e0d85ea1 passes four QSV/
VAAPI Direct/HLS routes/eight seeks/two FF plus two AMF-unavailable refusals and
independent HDMI captions/motion/audio.210prefs/CC/power restored, final activity/
provider0. Linked SETTINGS-005 is ledger-complete; owning results/Android compact
VALIDATION/CLEANUP retain evidence after87raw retirements. No Core/175/Windows
execution/publication claim; no unrelated matrix replay is a next step.

## Current2026-11-26 - FIXED-002 affected validation complete

Exact reported recording153.090/419.527s independently reproduces H.264 VAAPI
packed-header8192-bit overflow, not exhausted storage. Scoped metadata-only
ccrepack preserves hardware pixels/cadence/captions/INI/engines. Four90-frame
comparisons retain captions and30000/1001;10scope guards plus full native/EOF/
duplex/QSV/policy/rate/package tests pass. Linux349452c7/Windows8c0220cb wrappers
rebuilt, four engines byte-unchanged. Normal manager111501 installs232 with
unchanged Java and protected stock20. Unchanged Android115/92df378a passes
11Non-Pro routes/33real-source seeks plus FF; HLS caption/motion/audio and IJK
motion/audio independently reviewed over HDMI. All210prefs/CC/power restored,
final activity/provider0. Results/FIXED-002 and linked Android compact reports
retain exact scope; raw retired recoverably. No instant-seek, Pro/Windows
physical, native Web VAAPI or publication claim; mapped fix does not change
Web's native QSV route. No175/Core/original FFmpeg changes.

## Current2026-11-26 - MIM-PROBE-001 complete affected scope

Known file TS encodes enforce a5s discovery floor after cold/cache mapping;
larger/auto budgets, Copy, stdin and non-TS are unchanged. No forced FPS or
INI/engine changes. Isolated delayed-header test proves500ms produced90kFPS /
VAAPI error24; adequate probe discovers30000/1001. Both wrappers and full
native regressions pass. Normal manager232 now loads Linuxcc794701 with
stock20 protected. Old/current production requests on the exact recording and
four encoder policies pass actual output. Android115/92df378a completes18
Non-Pro/stock232 routes, Source6 QSV/software controls, explicit failure/
compatibility/UI and HLS session/default A/V gates.210prefs/CC/power restored,
final activity/owned sessions0. See artifacts/results/MIM-PROBE-001/RESULT.md
and REPRODUCTION.md; reviewed raw/staging retired recoverably. No publication,
Windows runtime or all-vendor execution claim; parents Android FIXED-001 and
provider MIM-PROBE-001. Original-stock per-client routing remains user-deferred.

## Current2026-11-25 - MIM-OUTPUT-001 scoped encoder policy

Consume private -sagetvencoderpolicy only on owned Direct encode requests.
Per-process in-memory server/prefer_hardware/software/hardware_only selection
does not edit authoritative INI. Hardware Only excludes software, unavailable
or malformed requests return78, and the private argument never reaches FFmpeg.
Both wrappers rebuild against four byte-unchanged engines. Executable CPU-only
guards pass; real CPU/provider and installed232 actual QSV/software concurrent
isolation/seek tests pass. Native Windows execution/every-GPU support is not
inferred. Parent FFmpeg Plugin MIM-OUTPUT-001 / Android SETTINGS-003 consumer
affected gates pass on final115/05697001: software/QSV/HEVC output, actual
status/export and native Pull with203preferences restored. Full native mapping/
raw-input/owned-stop and real independent HEVC segment regression pass unchanged.
First installed API502 and initial HEVC repeated frame did not recur in bounded
comparisons; causes remain unproven. No speculative GOP/decoder fix, shared
INI/Core/global routing/publication. Provider and Android compact results own
exact evidence and limitations; Windows/every-vendor support is not inferred.

## Current2026-11-24 - Windows185 qualification requested

Normal manager now loads FFmpeg0.1.35/MIM0.4.20 and final Web3.3.0 on stock
Windows185/Java8u441.37protected files and exact original INI remain intact.
Raw pipe131KiB8.15s ->34ms,1MiB+17stderr bursts68ms; registered native-Job
Java8 stop37ms/unrelated-process refusal pass. Scoped Windows D3D11adapter0
corrects reproduced software-frame QSV FrameType0; do not infer full hardware
decode/VPP support. OS-owned delete-on-close marker fixes independently proven
stock forced-stop orphan/caption409; final installed Direct Transcode repeated
seek/captions/actualEOF/cleanup passes. Four Non-Pro HLS delegates, completed
Copy, classic Fixed controls, native DVD and both browser recording/DVD rows
pass. Installed public-HLS actual decoderEOF/caption-clear passes WebKit/
software and Chromium/Auto QSV after the bounded final-fragment loader fix.
Native Core's legitimate terminal Pause remains distinct, not false EOF proof.

Growing HLS advances actual input70.7->92.0MB/frames128->941, then Windows
crashes0x13A. Matching-symbol dump names Portmaster kernel1.1.2/PMas/free,
not FFmpeg/Intel; user explicitly directs leave Portmaster and continue.
Post-reboot V: is absent from service scope; user authorizes SSH restoration.
One finite SYSTEM net-use action restores existing sagemedia mapping with no
password supplied, then removes its scheduled task. No firewall/share/Core
change. Approved idle-guarded restart of ONLY shared OpenDCT clears the
crash-stuck tuner3 handler. Actual growing71033 passes Non-Pro HLS playback,
Copy/Direct Transcode/classic Fixed controls; the HLS raw cleanup failure is
two independently proven pre-boot dead markers, recoverably retired, with
subsequent rows showing zero new custody. Recording71033 is cancelled/tuner
released;136 preferences/Non-Pro awake lease restored. HLS-004 complete512.
Owning Web backslash OPENURL fix is manager-installed/WAR9c4cecb7. Actual
growing Chromium/Auto and WebKit/Software plus fresh WebKit/Auto pass. Final
19:57Z185/232 recording/UI/client0, caption markers/jobs0,37stock files/INI
unchanged, Windows awake released; exact71037 cancelled/tuner3 released.
MIM-WIN-001 is ledger-complete to this scoped qualification, not universal
Windows certification. Earlier WebKit raw-QSV device failure/hung media read
does not recur on fresh Auto/four file/four Java8 raw comparisons; no exact
cause/proven additional fix. Keep its evidence and Portmaster caveat.
No publication,175 SageTV/232 installation change,
Windows in-place-rate or full-vendor claim. WINDOWS_CRASH.md retains external
failure evidence and the user's continuation decision. Earlier paragraphs
below are historical readiness/auth chronology, not current pending login.

### Historical readiness chronology (superseded by completion above)

MIM-WIN-001 resumes the requested Windows FFmpeg/MIM checks with Non-Pro25
and the Windows Web Client plugin; user explicitly requires stock Sage.jar
and plugin-only server updates. SSH22 responds but configured password
authentication fails. User was asked to correct private commissioning login;
never print passwords or guess alternatives. Existing MCP0.1.5 independently
reports recording/UI/client0, FFmpeg old Direct API ready/sessions0. Non-Pro
ADB confirms AFTMM25. No Web URL/installation is configured in the private
Windows record. No server mutation/restart or physical PASS is claimed.
Candidate0.1.32's three Windows packages match catalog MD5 and safe inventories;
local Windows MIM CLI0.4.17 passes. Compact READINESS.json records exact scope.
Owned resumable helper: workspace artifacts/temp/windows-mim-commission.py;
credentials load only from ignored Android config/firetv.toml/windows_fixed.
Next: correct SSH, verify current stock hashes/installed plugin inventory,
normal-manager dependency updates plus guarded restart, then affected Non-Pro
and actual Windows Web consumer gates. No publication or Linux matrix replay.

## Current2026-11-24UTC - MIM-QSV-001 corrected on stock232

Installed normal-manager FFmpeg0.1.32/MIM0.4.17; Linux wrapperd2c042eb,
Windows wrapperf706a2ff, four qualified engines unchanged. Standalone exact
post-seek experiments and GDB reproduce SIGSEGV in Intel libmfx-gen26.1.2's
H.264 worker without Android. CBR/captions/default async fails6/9; same CBR
with depth1 passes5/5. VBR depth1 passes6/6. Four longer outputs each decode
1437frames with1437A53 records and monotonic clock. This proves the crashing
component and effective queue mitigation, not a particular upstream source
line or universal Intel fix. Captions, GPU, bitrate/VBV/cadence are retained.

Non-Pro25/AFTMM/APK291eee40 Media3 and Legacy Exo pass actual classic Fixed
startup,42s seek plus sustained output, Pause/Play, ordered10s/70s/tail seeks,
actual decoderEOF/no replay and idle/no-orphan cleanup. HDMI shows readable
updating captions and advancing burn55.822->60.827s. First extended harness
checked an already-retired trace after EOF: corrected test order and actual
rerun pass, no Android playback change. Auto/sitefalse/settings restored.
Stock20 and engine hashes intact; no175/Windows install or publication.
Compact `artifacts/results/MIM-QSV-001/RESULT.md` owns full scope/results.

## Earlier2026-11-24UTC - optional Linux-QSV integration qualified

Normal-manager MIM0.4.16/FFmpeg0.1.30 on stock232 qualifies explicit runtime
CBR file control, native/mapped argv, Process ownership, absolute request
identity and reset-plus-progress confirmation. Both wrappers build,4engines
unchanged; mapping/EOF6/duplex1MiB17bursts/signals pass. Actual settings test,
Chromium/WebKit production-policy measured output/GPU/PID/continuity and
Non-Pro all-four supported manual/two automatic consumers pass. See owning
MIM-RATE-001/RESULT.md, WebWEB124 and AndroidHLS003. Sitefalse/backendauto
restored. Qualified profile only: classic non-runtime QSV still has known
post-seek rc139; Windows/NVENC/physical WAN/hardware decode are not certified.
No Core/stockFFmpeg changes or publication; no repeat of completed E1 matrix.

## Historical external QSV proof before integration

User requested external hardware proof before client changes. E1 passes on
stock232 installed plugin-owned engineceaf236a: baseline versus6->2->6Mbps,
actual video5999.394->1978.695->5923.077kbps, same PID29679/start/GPU descriptor.
Both60s runs decode cleanly,3600pictures, timestamps continuous;8offline guards
pass. All20stock/engine/probe/INI hashes unchanged, no active users/recordings,
restart, runtime/client/provider changes or publication. New reusable external
harness lives in code/mim/tests/run_hardware_rateadapt.py; compact result and
EXTERNAL_QSV.json under artifacts/results/MIM-RATE-001. Raw completed evidence
retires to rootdeleteme/CLEANUP.json. Parent remains open; next work is explicit
runtime capability/results and shared provider integration, not another
identical QSV test. NVENC/Windows/audio/captions/network/client scopes untested.

## Current2026-11-21 — MIM-HLS-001 development complete

Unpublished0.4.15 adds the negotiated responsive-HLS QSV IDR scope; ordinary
Fixed, Copy, other encoders and legacy Direct stay unchanged. Both wrappers
rebuilt; all four qualified FFmpeg/FFprobe engines unchanged. Mapping/negative/
switch/crash containment, raw EOF6, duplex1MiB/17bursts and bounded signal PASS.
Real local CPU HLS first completed segment2525→472ms (2.007→1.006s),20s source
natural14.372s completion proves6s initial burst followed by steady pacing.
Linux wrapper68b077e36afa95b44883e908a4c2844c84c808b7d484a67f68caeaf036944094;
Windows wrapperf6639bd969a1c36343ec5f20fa641b594bda41a90cc416166617c07fa57a1669.
Local runtime packages verified against exact final outputs; paired FFmpeg
Plugin0.1.28 is built, NOT installed/published. No server, INI, physical GPU/
Windows/Android/WAN claim; stock runtime remains unchanged. Compact
artifacts/results/MIM-HLS-001/RESULT.md and CPU_HLS.json.

## Current task reconciliation2026-11-20

MIM-STDIN-001 available Linux source/package/one-picture/legacy Fixed/caption/
teardown scope is COMPLETE using Web WP08-006/WEB087 and Android GATE-001/502
plus later MIM-PIPE-002 acceptance. MIM-FIXED-001/002 were stale duplicates of
the owning FFmpeg plugin's completed contracts and this runtime's checked
MIM-FIXED-003 transport matrix; now ledger-only. Physical Windows pipe/owned
DVD and independent vendor/promotion conditions stay separate. No runtime,
engine, INI, install or publication change. Older running/three-hour/pending
legacy-Fixed notes are superseded; no background runner remains.

Current2026-11-19 21:43Z: MIM-PIPE-002 moved to ledger after real same-channel
WTTW fullGPU natural194346960s/28640phoneframes/exit0/ENDLIST/ownedcleanup,
CBS494s and affected one-picture/DVD/caption/control/media/package proof.
This is scoped Linux raw-duplex qualification, not original84256 missing-tail
cause certification.0.4.14/FFmpeg0.1.27 and stock20/INI/engines unchanged.
MIM-STDIN-001 legacy Fixed and physical Windows remain separate. Web elapsed
3hour source1444 run now owns one public HLS producer; no restart/competing
encoder until it retires. No publication or Core change.

Current2026-11-19 21:16Z: installed FFmpeg0.1.27/MIM0.4.14 unchanged;
Web194346 WTTW natural fullGPU D/F/E completion now PASS960.392s/28640actual
phone frames, clean producer exit0/ENDLIST and owned recording/profile/schedule
cleanup. Web100/101 caption-only corrections are installed separately202559;
actual PMT/EOF/reconnect, original UK and ordinary90sEOF pass. Original84256
file/tail absent, so no exact failed-tail replay claim. Old runner ACTIVE notes
below are historical. No Core/INI/engines/Windows/publication change.

## RESUMED2026-11-19 — MIM-PIPE-002

17:19Z: real-media28361 and deterministic packages52428 PASS. Paired
FFmpeg0.1.27/MIM0.4.14 installed through normal manager39001 on stock232;
guarded restart171009Z, exact verification171125 PASS. Linux wrapper8fc256aa,
plugin JARdd1fc8e0,20stock/INI/engines unchanged. Web natural-completion
runner27016 ACTIVE after exact phone readiness171829. No competing encoder
or inspector; physical growing/end/DVD/caption acceptance remains pending.
Queue has a64KiB read watermark and at most one1024byte read overshoot
(less than65KiB), not an unbounded producer queue.

Bounded64KiB raw queue/nonblocking child input/POLLOUT fixes independently
reproduced stdin/stderr cycle. Preserve queued bytes before real EOF and old
control mode; Windows forwarding unchanged. Before18850 timeout10s; after
28025/55623 exact1MiB+17diagnostic bursts, rawSIGTERM6ms/unrelated process,
EOF6 and mapping/control/isolation PASS. Both wrappers0.4.14 rebuilt35651 with
four unchanged qualified engine hashes; real-media28361/package52428 running.
NO server install yet, no public release. Paired FFmpegPlugin0.1.27 next normal
manager only; continue actual growing/startup/end rather than provider stop.

## Historical PAUSED2026-11-19 at15:57Z — Web097 dependency investigation

User paused all work. No running test/inspector/manager. ESP firmware keeper
OFF;2320recordings/encoders, protected stock20 unchanged. Installed wrapper
remains0.4.13; no C++ source/version/engine/INI changes this turn.

Added offline tests code/mim/tests/{run_raw_duplex_tests,raw_duplex_child}.py.
Existing unified DEV /project maps this source. Actual test18850 FAILS before
fix: child emits diagnostic bursts larger than pipe capacity then reads raw
input; Linux run_child_posix blocks in write(pin[1]) and cannot drain child's
stderr. Test terminates only its own created process group/temp tree after10s.
This deterministic synthetic defect is not yet proven the original Web097
broadcast stall cause. No runtime fix applied. Required project instructions
and four takeover docs fully read. On resume implement bounded nonblocking
RAW child-input queue/POLLOUT and delayed EOF after queued bytes, preserve
control semantics, then run fail-before/after duplex+exactEOF+control/media
gates. Build/package only via established unified/plugin-manager path, never
replace stock FFmpeg/Core or copy installed runtime directly.

## Current13:19Z — candidate installed through normal manager

MIM0.4.13/FFmpeg Plugin0.1.25 installed after independent0recording/UI/client
proof and one authorized232 restart13:09:31Z. Wrapper and JAR match packaged
bytes;20protected stock files, authoritative INI24c1652f and both engines
match baseline. Six raw-EOF count/hash cases, mapping/control/crash containment,
real-media/growing/switch/metadata/remux and init/package gates PASS. Both
wrappers built against unchanged four engines; Windows CLI version passes,
physical Windows remains deferred. Actual iPhone one-picture input now makes
one HLS segment with2104highlight pixels: original NAV-only loss corrected.
Safari then rejects zero TARGETDURATION, a separate owning Web serving defect
being qualified there. No Core/INI/public release or blanket physical PASS.

## Current2026-11-18 — MIM-STDIN-001 required Web still-menu dependency

Stock232/Web113129 generated fixture78957 has one video picture/18432byte
menu. Same real FFmpeg CLI decodes1frame; SageTVTranscoder/MIM sees NAV only.
Linux raw pipe forwards1024bytes then unconditionally handles concurrent HUP,
discarding remaining buffered input. Deterministic synthetic1025→1024 fails
before; corrected read-on-POLLIN|POLLHUP until read()==0 passes6count/hash cases
0/1/1024/1025/18432/131072. No browser can restore lost decoder input, so fix
owning runtime, not Core/server installation. Source candidate0.4.13; paired
FFmpeg plugin0.1.25 follows normal manager only. Both wrapper builds/affected
control/media/packages/actual still and caption tests remain; no install/PASS
from this local gate alone. Preserve FFmpeg/probe bytes, INI and stock20. No
public release or Windows physical matrix; continue after provider checkpoints.

## Stock232 dependency correction complete (2026-11-09)

MIM-MAP-001/parent container STOCK-005 is current priority. TheChase classic
Fixed supplies no -map; MIM's subtitle preservation added only -map0:s?, so
real DVB input yields940bytes without A/V. Explicitly mapped MPEG-2 fallback
passes. Client/native/Direct are healthy, but cannot repair omitted FFmpeg
streams. Candidate0.4.12 extends subtitle maps only when the output already has
explicit mappings; automatic A/V and first compatible subtitle stay automatic.
No stream guessing, codec/driver/Core change. Both wrappers compile; Linux
mapping/lifecycle/containment and real-media tests pass. Both engine/probe pairs
are byte-identical to public0.4.11 packages (engine banner0.4.10). Windows
wrapper --mim-version passes locally; no new Windows physical matrix claimed.
Local unpublished FFmpeg Plugin0.1.7/MIM0.4.12 IS installed via the real manager
on stock232, with guarded restart20:15:58UTC and protected hashes unchanged.
Actual unmapped TheChase classic Fixed/DVB seek/pause passes, as does requested
Direct with endpoint unavailable => unavailable_stock_fixed; re-enabled owned
Direct transcode/DVB also passes. HDMI independently shows readable captions
and picture. Explicit-map regression and generated MPEG-2 fallback pass.
Automatic selection preserves the first compatible subtitle, not every
language; explicit-map/Direct still includes all requested subtitle streams.
Compact evidence is container artifacts/results/STOCK-005/RESULT.md.
MIM-MAP-001 is ledger-complete. Public0.4.11 remains immutable; no publication.

## PLUGIN-RELEASE-001 published and catalog submitted (2026-10-09)

Public beta: https://github.com/opensagetv-vibe/opensagetv-vibe-ffmpeg-mim/releases/tag/v0.4.11
Tag a2ca1d00faa32319f03383fae4aab57248c5b0c5 has green CI and3 independently
downloaded/digest-verified assets. Exact runtime MD5s verified against the
paired FFmpeg0.1.5 catalog manifests. Upstream plugin catalog PR127 is OPEN/
MERGEABLE: https://github.com/OpenSageTV/sagetv-plugin-repo/pull/127
Availability in the ordinary plugin manager awaits merge/aggregate generation.
No server install/restart. Completed task moves to ledger; remaining physical
limitations below remain. Documentation-only follow-up leaves the tag fixed.

Qualification detail: user approved plugin binary/catalog updates. MIM0.4.11 wraps byte-identical
qualified0.4.10 FFmpeg/FFprobe engines: downloaded base SHA256 Linux91d5f759,
Windowsd857b637; exact engine/probe comparisons pass. Both current wrappers
cross-build in the reusable target toolchains. Linux CLI/mapping/lifecycle/
containment and static/package contracts pass; new Windows physical execution
is not claimed. Deterministic payloads: Linuxb0113e249bacd176722ff4bd4460c5e349f765469e485c5d16676b93026ddd90,
Windows5f0643d343e44ffcb02a22f03dd5d1e516488d97742f68638b231a3f35e74207.
The FFmpeg engine banner remains0.4.10 intentionally. Pair with FFmpeg Plugin
0.1.5. Release/source CI/public hash validation precede the SageTV catalog PR;
no test-server install/restart or broad matrix is part of preparation.

## MIM-DIRECT-CAP-001 (2026-10-08)

Stock175's old plugin wrapper forwarded private Direct options into FFmpeg,
causing exit8 before video. Add explicit ownedDirectStreams=true; plugin
requires this typed feature, not executable presence. Affected MIM CLI,
mapping, lifecycle and crash-containment suite passes. Only plugin-owned175
runtime was upgraded: static MIM6e80a2d9, FFmpegceaf236a, probeb9b6bed1.
Actual-container execution/ABI preflight passes, rollback copies retained,
INI unchanged during binary replacement, stock Sage.jar/root FFmpeg unchanged.
This is a test candidate, not a canonical rebuilt/published runtime package.
Normal owned175 playback and both fallback paths now pass;232 VAAPI hardware
decode/encode is confirmed, with unchanged protected files and rollback copies.
MIM-DIRECT-CAP-001 source/Linux commissioning closes. Canonical paired Linux/
Windows release payloads still require the existing release-build gate before
publication; no new Windows runtime or whole-platform matrix claim.

## MIM-FIXED-003 transport closure (2026-10-05)

The caption/subtitle transport gate is complete. Prior Linux and Windows
physical runs cover the timed CEA side channel, preserved Teletext/DVB MPEG-TS
PIDs, completed and growing MPEG-2/H.264 sources, language/service changes,
seek, pause/resume, channel/program replacement, fallback, EOF, repeated
teardown, and zero-orphan cleanup. The final replacement-HD200 run on stock
`.175` retained normal legacy MPEG-2/CEA, H.264/AC-3, authored-DVD, STOP/Home,
and growing channel-transition behavior. The lack of legacy Teletext/DVB
rendering was reproduced as the stock 2010-era FFmpeg boundary, not a MIM
regression. Stock `Sage.jar` was unchanged. Local physical evidence is indexed
at workspace `artifacts/mimfix003-hd200/RESULTS.md`.

## 0.4.10 public prerelease (2026-09-29)

The affected MIM behavior suite, static contracts, and full Linux/Windows
runtime builds pass against FFmpeg n9.0.1. Deterministic SageTV runtime packages
were produced with these SHA-256 values:

- Linux amd64: `91d5f7593cd9ca44b09a1cf01b6803b7971fbe7db6b235acd7bebd2cddd076fd`
- Windows x64: `d857b6379145859acec2b65a0f274ff66459beccaaad76448cfcffeaf5138e40`

The paired FFmpeg Standard plugin 0.1.3 source, stock-JAR contracts, launchers,
and deterministic packages also pass. Unrelated hardware/device matrices were
not repeated under the impact-based release policy.

The public v0.4.10 prerelease contains both runtime packages. Downloaded assets
match the hashes above, and the current GitHub repository workflow passes.

## Standard takeover

Read `AGENTS.md`, `README.md`, `TASKS.md`, and `WORKFLOW.md`, then use the common
root commands. Changed-files packages live in `artifacts/downloads`. Install
means the non-Android MIM test suite and never enables MIM by default.

Current state: MIM 0.4.10 and FFmpeg `n9.0.1` build successfully for Linux amd64
and Windows amd64 in the single `opensagetv-vibe-dev` environment. Generated
artifacts and checksums live under `output/<target>` and are not committed.
The Linux/Windows toolchain Docker stages are owned by
`opensagetv-vibe-build-env`; this repository has no standalone Docker image or
container lifecycle.

The current Direct-session build passes the deinterlace policy matrix. Linux
`.232` uses full-GPU VAAPI decode and H.264 encode for Auto, On, and Off.
Windows stock server `.185` uses full-GPU QSV decode and encode with Off;
Auto/On accurately use the mixed fallback because Haswell QSV VPP rejects the
interlaced surface contract. With Off, non-Pro Fire TV `.25` passed owned
startup, hardware Android decode, FF/REW, pause/resume, event-225 CEA delivery,
and clean teardown against both platforms. `.232` ended with zero caption and
Direct sessions and no MIM/FFmpeg process. The rebuilt Linux and Windows
wrapper hashes are respectively
`79640cb17e6fd25a81920b73721cd417c8761ef50933a525a004c167481943ee`
and `916540ab559d2277c2e6ac96998382704266ce7ff4e4e82556d65cc8d24e7d89`.

The unreleased tree includes `--mim-hardware-test`, a bounded synthetic
MPEG-2-to-H.264 diagnostic for the sibling Standard plugin. It reports decode,
hardware filter, encode, complete hardware pipeline, software fallback, and a
separately identified compatibility pipeline. On Windows test server `.212`
with Intel HD 4600 driver `20.19.15.5126`, native QSV decode/filter/full
pipeline fails with MFX session error `-9` while QSV encode passes. The tested
D3D11VA decode, software scale, QSV encode compatibility pipeline passes.
K1100M NVENC still fails because the legacy driver cannot expose
`cuMemAllocAsync`. The command deletes its synthetic fixture and does not
change `ffmpeg.real.ini`.

Windows capability discovery is now physically commissioned on the `.212`
SageTV host. The former `_popen` probe was routed through `cmd.exe`, whose
first-quoted-token parsing broke the FFmpeg path under `Program Files` and
reported every backend unavailable. MIM now uses `CreateProcessW`, captures
the child output directly, and runs bounded one-frame hardware preflights.
The installed development wrapper selects Intel QSV; QSV and libx264 pass,
while the legacy Quadro K1100M fails modern NVENC initialization at
`cuMemAllocAsync` and is correctly rejected. The prior Windows wrapper remains
recoverable beside the runtime as
`ffmpeg_MIM.exe.before-win-probe-fix-20260926`.

The optional DVD transform ownership is explicit. MIM continues to expose
`dvdStreamTransform` through `--mim-capabilities` and implements
`-sagetvdiscstream`; the sibling SageTV FFmpeg plugin is the only component
that launches and manages that transform. Updated Core discovers a generic
`dvd_mpegts_v1` provider and otherwise stays native. Core contains no MIM JSON,
custom flags, executable lookup, or child-process code, and stock Core remains
supported by the plugin's ordinary Fixed/MIM path.

The repository syntax test and pinned Linux/Windows validation pass after this
ownership clarification (`n9.0.1`, Linux PASS, Windows PASS). No MIM source or
binary behavior changed.

MIM 0.4.9 restores the stock SageTV metadata-parser contract with current
FFmpeg. SageTV still sends its private `-dumpmetadata -v 2 -i FILE` command;
MIM removes the unavailable switch, forces FFmpeg info output, and converts
only stream-index delimiters from `Stream #N:M` to `Stream #N.M`. Both target
platforms buffer partial stderr lines, and Linux captures metadata stderr even
when normal FFmpeg stderr logging is disabled. Real FFmpeg 9 integration and
the full lifecycle/media suite pass. On the isolated `.232` server, a normal
full reindex restored the unmodified `Beauty And The Beast.mkv` as Matroska,
2:09:14, 2151 kbps, H.264, two AC3 tracks, and DVD subtitles. The guarded MIM
component installer set mode 0755, recorded a rollback backup, restarted only
the Vibe container, and passed its in-container status check. Stock `.175` was
not modified.

The matching stock MiniPlayer MKV playback failure is also corrected. SageTV's
legacy Push command omits `-vcodec` and requests `-f dvd`; the default copy
branch used to return before the existing DVD-to-MPEG-TS mapping, causing
FFmpeg to reject copied H.264 with return code 234 and emit zero bytes. The
mapping now applies to both copy branches, while `-fps_mode`/`-async` are
removed from stream-copy jobs. Real FFmpeg H.264/audio remux and full decode
pass. On `.25` against isolated `.232`, `Beauty And The Beast.mkv` visibly
rendered through Media3 hardware AVC, with advancing audio/video and 42 MB of
initial Push data; FF, REW, and pause/resume recovered in 573, 330, and 328 ms.
The source MKV and stock `.175` server were not modified. Screenshot evidence
is retained by the Android project as
`artifacts/firetv/20260910-024426_mim-mkv-remux-playback-restored.png`.
The revisioned component package
`opensagetv-vibe-mim-4741072da29b.tar.gz` was then installed through the guarded
component updater on `.232`; its archive SHA-256 is
`655809234f1aeb16c69c97bb56619c5822f389c78eab781bf861deeca64a9da0` and its
rollback backup is `.component-backups/mim-20260910-025236`. A post-install
physical run again passed startup, single FF (334 ms), single REW (327 ms), a
16-command mixed FF/REW stress sequence (364 ms), pause, and resume with the
hardware AVC decoder, valid surface, advancing video/audio output, and no
player error.
The final unified-build SHA-256 values are
`de3f724c661027d668c5f5d39553f09d0fff29c1b87c917d190b6700c50ba883`
for Linux `ffmpeg_MIM`,
`0f925398bb48c83c31bf8f9f7673c6c4450b770b720210a2065b5b803db1d856`
for Linux `ffmpeg.real`,
`bb717817cd5ab27e98d9a5a73dede85c48c8eb3561426def295b2c73d43f579e`
for Windows `SageTVTranscoder.exe`, and
`23e00040fdcc07e5e7dd6b4d70b59e5e233b5b2155cdfb20ecb1d0d66b7722e9`
for Windows `ffmpeg.real.exe`.

The 2026-09-09 stock-era thumbnail compatibility work passes native/static and
real FFmpeg 9 integration. The exact SageTV command, including private
`-minpix*` switches, numeric `-vsync`, removed `-deinterlace`, and the old
x:y:w:h `crop=0:8:0:0` expression, produced a valid 512x288 MJPEG after the
narrow thumbnail-only rewrite. The rebuilt Linux wrapper SHA-256 is
`2a178d9689fd46947ff8e84496e5dc160f87143a14292565d511889ed2fdfb84`.
The complete lifecycle/media suite passed with 1659 ms deliberate partial-join
first output and 235/270/303 ms repeated starts, plus full decode, teardown,
and orphan-process checks.
It is staged only in the isolated Vibe server appdata; the previous wrapper is
recoverable from `.component-backups/mim-thumbnail-crop-20260909-1222`.
Physical SageTV commissioning awaits a normal restart of `.232`; stock `.175`
was not modified and remains the primary Android compatibility baseline.
All maintained shell entry points carry executable Git metadata. Keep those
mode bits intact so fresh Linux and GitHub Actions checkouts can invoke the
scripts directly; repository CI uses `actions/checkout@v7`.

The 2026-09-05 clean target rebuild produced Linux `ffmpeg.real` SHA-256
`3e77761abc5a430f8ff43041255e7612e6c988ced373697e4772a79686634ae0`
and `ffmpeg_MIM` SHA-256
`67617a7a0de3ee0405f757a28c86490d570c9e10aec9a4e14cb9ddd9419047f7`.
Windows `ffmpeg.real.exe` and `SageTVTranscoder.exe` SHA-256 values are
`cc4e4ba91672ddcedf16be7526ca4c4bb5d5441b38ed92d4bfe25a87302af60f`
and `fd6e3923ce6dfa3e50fe7964a98cea614132e654c729917df96c7bf3d08c91e9`.
The complete non-Android 0.4.7 gate passes on the refreshed unified image:
installer backup/rollback, MIM option/control/crash containment, completed
media, growing join-in-progress, three repeated switches, full A/V decode, and
orphan-process checks. The measured first output was 1610 ms for the deliberately
partial join and 175-177 ms for the three complete repeated starts. Physical
Android hardware commissioning also passes; AMD/NVIDIA hardware and
long-duration promotion soak remain separate gates.

Version 0.4.7 makes the A/53 input-decode policy cross-vendor. With caption
preservation enabled, QSV, VAAPI, and NVENC jobs decode in software so an
accelerated MPEG-2 decoder cannot discard `AV_FRAME_DATA_A53_CC`; GPU
filter/upload/encode remains active and `-a53cc 1` carries the station's real
captions. This does not inject synthetic captions into live television. The
synthetic timestamp injector exists only in the Android test-fixture tooling.

`settings.ini` is explicitly checked out with LF endings. Keep that
`.gitattributes` rule: Windows CRLF conversion changes sourced shell values and
causes the unified toolchain pin check to fail during a fresh-clone build.

The complete non-Android suite passes. It covers installer backup/rollback,
argument mapping, `videorateadapt`/`inactivefile`, EOF and signal teardown,
failure containment, completed and growing MPEG-TS, joining a partially written
recording, repeated 59.94 fps starts, audio/video integrity, and orphan checks.
The 2026-08-28 Linux and Windows rebuild and subsequent install gate passed;
the test suite was also proven not to mutate the Linux release checksums.
On the commissioned Unraid Intel i915 host, VAAPI is the stable default and
physically passes completed-recording controls plus repeated live 2.1/5.1
changes through Android Media3, legacy ExoPlayer, and the tested GSY delegates.
The wrapper reports `backend=vaapi`, `encoder=h264_vaapi`, software input
decode, and hardware encode. It preserves A/53 captions with `-a53cc 1`.
Completed MPEG-TS seek requests preserve SageTV's exact requested time by
default. The bounded input-preroll/output-offset workaround remains opt-in
because it shifted visible timeline and caption presentation by about five
seconds on the commissioned path.
The final exact 0.4.6 deployment passed the Android Media3 hardware Fixed gate
for the Meet the Press recording and four live 2.1/5.1 changes. Fail-closed
status evidence recorded fresh matching jobs, `state=stopped`, and
`activeJobs=[]`; see the Android repository artifact
`artifacts/firetv/fixed-mim-20260829_234208/FIXED_MIM_MATRIX.json`.

The latest exact 0.4.7 seven-selection hardware-only matrix is retained in the
Android repository at
`artifacts/firetv/fixed-mim-20260830_180555/FIXED_MIM_MATRIX.json`. The safe
completed-file warm probe is 512 KiB/500 ms/1024 packets; the old 64
KiB/100 ms/128 packet cache caused about five seconds of A/53 drift. Row-14
Fixed/MIM and Push screenshots at `20260830-190054` and `20260830-190557`
show the stable middle cue within one second of the STV timeline without
covering it. The deployed MIM wrapper SHA-256 is
`4b73733245dfe4ae83a17b90f6e315f7bf2a36daf52290671ad16e057b138993`.
The repeated Fixed/MIM FF, REW, and FF_2 gate also passes: 328-331 ms A/V and
caption recovery per operation, 4 ms final cadence drift, and retained
post-seek screenshot `20260830-191129_caption-media3-fixed-visible.png`.

Intel QSV is retained as an experimental option but is not the commissioned
default: direct stress runs reproducibly exited with return code 139 on this
host. `linux_preference=vaapi,qsv,nvenc,software` and
`hardware_decode=false` are therefore deliberate. A forced invalid render
device selected and reported `backend=software` / `encoder=libx264`; Media3
then passed completed and live gates. Both live config copies were restored to
`/dev/dri/renderD128`, and a post-restore dry run selected VAAPI again.

`MIM_ENABLED=false` remains the mandatory stable default. The former IJK
fourth-transition and legacy-Exo software pause/play failures now pass repeated
physical commissioning on the Intel host. The exact 0.4.7 component package
was installed on the isolated Unraid test server through the appdata-only
update path; health and rollback checks passed without restarting protected
production SageTV or OpenDCT. Real AMD VAAPI and NVIDIA NVENC devices remain
unavailable. Static MIM tests validate command construction for those backends
but are not physical compatibility evidence.

The runtime image installs Linux files only. Windows artifacts remain deliverables for native Windows SageTV.
# Current RX5500 native Windows work — 2026-12-07

MIM-AMD-WIN-001 is active, native Windows first by user request; Docker/WSL
STOCK-012 is queued with its former NVIDIA deployment stopped. Same enrolled
Windows host now uses USB NIC .176. RX5500 is DXGI0; protected stock Core and
installed engines are unchanged. Native service is temporarily Manual/Running;
its previous Stopped/Disabled state and all settings are checkpointed.

Standalone H264/HEVC AMF, D3D12 and VAOn12 output strictly decodes. API-specific
decode/filter failures remain non-PASS. Four same-process rate experiments
accept commands but packet bitrate does not fall: no AMF/D3D12 in-place claim.
First actual Non-Pro HLS attempt fails502. Installed logs identify the invalid
64x64 AMF preflight; the otherwise identical 320x180 probe succeeds on both AMF
and D3D12 (active/20261207T094047Z-preflight-dimensions-proof.json). Client-first
boundary: clients cannot correct the provider's private synthetic probe.
0.4.34 fixes native Windows geometry, then actual Non-Pro HLS/Push/HTTP/WS
startup/three seeks/captions/pause pass their initial scope. Actual AMF argv
also exposes missing Auto/On software-frame filtering and invalid preset name.
0.4.35 corrects those Windows-only mappings, passes full native regression,
and is manager-installed/loaded095918Z as wrapper4583e792. Four qualified
engine bytes remain unchanged. Affected final consumers/pixels remain active.
Do not equate encoder output/API availability with all-path qualification.
Recovery124320Z proves desktop restart12:35Z/no new dump; the earlier network
loss remains unexplained. Dedicated WSL has no containers/JVM/encoders and is
stopped with its exact keeper temporarily Disabled before native resumes.
All38 baseline protected files, engines and installed.35 match; AMF backend
and independently idle MCP verify. New HTTP/WS audio gate and all four actual
HDMI1000/440Hz witnesses pass. Seven ordinary transport rows125214Z pass.
Continue remaining native fallback/adaptive/source/browser/growing gates;
Docker remains queued. Owned SYSTEM awake lease now expires15:45:54Z,
persistent CPU-idle plan unchanged. Restore keeper-enabled state at cutover.
[Current progress and exact evidence](artifacts/active/MIM-AMD-WIN-001/PROGRESS.md).


## STOCK-020 bounded mitigation and Codex185 review - 2026-12-14

Reviewed current185 handoff/tasks/final reports over enrolled SSH: newest ZIP42e720c6 is unchanged; standalone Mesa completion leaves installed SageTV/provider/client acceptance open. Explicit no-A53/single-worker installed trial still hit the ordinary startup assertion and was reverted. Final MIM sourceadd48bd8 refuses the exact staged driver's runtime capability before cached positive proof; no underlying Mesa repair claimed.

Private provider manager0.1.42.20261214.5 loads qualified MIM0.4.41 Linux9c1052fd, Windows22e97203, runtimeZIPc3b01f50; provider and allfour engines unchanged. Full MIM suite/ABI/build pass. Retained nine-patch driver127a643e/imagee527a36b on UHD770 passes ordinary Chromium/WebKit HLS: measured2512.7 -> 2013.5 -> 2506.3 and2514.7 -> 2009.3 -> 2439.7 kbps respectively, exact unchanged encoder PID/start within each row, strict A/V clocks/readback, authored HI captions,30/10/55s seeks/EOF. Initial fallback recovery test exceeded the existing25% limit; corrected oracle preserves production bounds. This is scoped retained-driver evidence, not new-driver or physical iPhone acceptance.

Non-Pro remains ADB offline; original intermittent investigation stays policy-blocked/unresolved and newer Mesa is unqualified. All17 enrollment,37 native and20 lab stock hashes, native service/boot preserved. Both retained containers stopped, original image restored, site/Intel opt-insfalse, A53/decode defaults restored, exact staging catalog/listener retired and temporary ports released. No image/container/volume/cache removals. Parent remains open; Intel-before-AMD unchanged. Canonical/open-failure evidence retained. Detailed result: stock owner output/results/STOCK-020/rate-fallback-20261214/RESULT.md; remote completion review: codex185-review-20261214/RESULT.md.
