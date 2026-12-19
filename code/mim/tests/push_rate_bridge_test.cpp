#define main mim_program_main
#include "../sagetv_ffmpeg_mim.cpp"
#undef main
#include <cassert>
int main(int argc,char** argv){
    assert(argc==2);fs::path root=argv[1];
    assert(intel185_runtime_rate_driver_refused("1c14f27bfd5c4e98ef09772fb8017bf095dbd2d0d007a1e896149b3efacbe303"));
    assert(intel185_runtime_rate_driver_refused("bfb98de64d338bb83cc6e6b0ed4028bd106c599c459207aca0e61080131c0887"));
    assert(!intel185_runtime_rate_driver_refused("127a643e020a0f9bcbfd42f868d9d7cd4c3199af44ee497b9ff9bee45164320a"));
    assert(intel185_runtime_rate_driver_refused("1549122d12265faabedde9babd81146d23074e6d3e17962d2752d3afacf102b9"));
    assert(intel185_runtime_rate_driver_refused("0dd5c3a3c20b06b5c8430d8f7bd5faf4fc70f6a884e1d3588a9e67106970844b"));
    assert(intel185_runtime_rate_driver_refused("669630a96f72ec8e96b16de2930208bd06589a7b1f0fc027806e911e5f0cfd70"));
    assert(intel185_runtime_rate_driver_refused("188ea4dfd19f5cc90cad9da90230ddbdfbce981dbadd71714bd1a9bc5eec9252"));
    assert(intel185_runtime_rate_driver_refused("cf614c8fc01c3842eb9a1f3cba9802452264016d8f2bec8610d9fa50544d5069"));
    assert(!intel_vaapi_rate_patch_identity("188ea4dfd19f5cc90cad9da90230ddbdfbce981dbadd71714bd1a9bc5eec9252",true,true,true));
    assert(!intel185_runtime_rate_driver_refused(""));
    assert(intel185_runtime_rate_driver_refused("079c1aad46d833d2011e05bfdc3206a53f01fe89688ff4e617cd2c354d198435"));
    assert(!intel185_runtime_rate_driver_refused("14e1b7e60f4255cd0e2e49cb3654e9bf9015f5b5d9e9f48ee7ea6cb223b24b94"));
    assert(intel185_open_gop_driver_version("14e1b7e60f4255cd0e2e49cb3654e9bf9015f5b5d9e9f48ee7ea6cb223b24b94")=="26.3.2");
    assert(intel185_open_gop_driver_version("079c1aad46d833d2011e05bfdc3206a53f01fe89688ff4e617cd2c354d198435")=="26.3.2");
    assert(intel185_open_gop_driver_version("1c14f27bfd5c4e98ef09772fb8017bf095dbd2d0d007a1e896149b3efacbe303")=="26.2.4");
    assert(intel185_open_gop_driver_version("unknown").empty());
    assert(intel_vaapi_driver_path_allowed("/opt/vibe-wsl-d3d12/lib64/libgallium-26.2.4.so"));
    assert(intel_vaapi_driver_path_allowed("/opt/vibe-wsl-d3d12/lib64/libgallium-26.3.2.so"));
    assert(!intel_vaapi_driver_path_allowed("/tmp/libgallium-26.3.2.so"));
    assert(!intel_vaapi_driver_path_allowed("/opt/vibe-wsl-d3d12/lib64/libgallium-unknown.so"));
    for(const auto& prefix:std::vector<std::string>{"","yadif=deint=interlaced,"}){
        const std::string original=prefix+"format=nv12,hwupload,scale_vaapi=w=%w%:h=%h%";
        auto unchanged=original;assert(!wsl_vaapi_software_resize(unchanged,false)&&unchanged==original);
        auto corrected=original;assert(wsl_vaapi_software_resize(corrected,true));
        assert(corrected==prefix+"scale=w=%w%:h=%h%,format=nv12,hwupload");
        assert(!wsl_vaapi_software_resize(corrected,true));
    }
    for(const auto& value:std::vector<std::string>{"format=nv12,hwupload","yadif=deint=interlaced,format=nv12,hwupload","custom_filter,format=nv12,hwupload,scale_vaapi=w=%w%:h=%h%","deinterlace_vaapi,scale_vaapi=w=%w%:h=%h%","scale_cuda=w=%w%:h=%h%"}){
        auto unchanged=value;assert(!wsl_vaapi_software_resize(unchanged,true)&&unchanged==value);
    }
    std::vector<std::string> vaapi{"-i","source.ts","-c:v","h264_vaapi","-bf","0","-f","mpegts","-"};
    const auto original_vaapi=vaapi;
    auto web_rate=original_vaapi;
    web_rate.insert(web_rate.end(),{"-map","0:v:0","-c:v","copy","-f","mpegts","pipe:1"});
    const auto original_web=web_rate;
    assert(!apply_intel185_software_rate_profile(web_rate,false)&&web_rate==original_web);
    assert(apply_intel185_software_rate_profile(web_rate,true));
    assert(get_output_opt_value(web_rate,{"-sei"})=="-a53_cc" && get_opt_value(web_rate,{"-filter_threads"})=="1");
    assert(web_rate.size()==original_web.size()+4);
    assert(std::equal(original_web.end()-8,original_web.end(),web_rate.end()-8));
    const auto prepared_web=web_rate;
    assert(apply_intel185_software_rate_profile(web_rate,true)&&web_rate==prepared_web);
    for(const auto& option:std::vector<std::pair<std::string,std::string>>{{"-sei","+a53_cc"},{"-filter_threads","4"},{"-bf","2"},{"-c:v","h264_qsv"}}){
        auto incompatible=original_vaapi;set_output_opt(incompatible,{option.first},option.first,option.second);
        const auto saved=incompatible;
        assert(!apply_intel185_software_rate_profile(incompatible,true)&&incompatible==saved);
    }
    auto gpu_decode=original_vaapi;gpu_decode.insert(gpu_decode.begin(),{"-hwaccel","vaapi"});
    const auto saved_gpu=gpu_decode;
    assert(!apply_intel185_software_rate_profile(gpu_decode,true)&&gpu_decode==saved_gpu);
    std::vector<std::string> intel_graph{"-hwaccel","vaapi","-hwaccel_output_format","vaapi","-i","source.ts","-vf","deinterlace_vaapi,ccrepack","-c:v","h264_vaapi","-f","mpegts","-"};
    const auto untouched_graph=intel_graph;
    assert(!apply_intel_wsl_vaapi_filter_guard(intel_graph,false)&&intel_graph==untouched_graph);
    assert(apply_intel_wsl_vaapi_filter_guard(intel_graph,true));
    assert(get_opt_value(intel_graph,{"-filter_threads"})=="1");
    assert(get_output_opt_value(intel_graph,{"-vf"})=="deinterlace_vaapi,ccrepack");
    assert(!apply_intel_wsl_vaapi_filter_guard(intel_graph,true));
    for(const auto& codec:std::vector<std::string>{"copy","hevc_vaapi","h264_qsv","h264_nvenc","libx264"}){
        auto other=untouched_graph;set_output_opt(other,{"-c:v"},"-c:v",codec);const auto before=other;
        assert(!apply_intel_wsl_vaapi_filter_guard(other,true)&&other==before);
    }
    auto explicit_graph=untouched_graph;explicit_graph.insert(explicit_graph.begin(),{"-filter_threads","4"});
    assert(!apply_intel_wsl_vaapi_filter_guard(explicit_graph,true)&&get_opt_value(explicit_graph,{"-filter_threads"})=="4");
    auto software_frames=untouched_graph;remove_opt_value(software_frames,{"-hwaccel_output_format"});
    assert(!apply_intel_wsl_vaapi_filter_guard(software_frames,true));
    assert(!apply_wsl_vaapi_reference_guard(vaapi,false)&&vaapi==original_vaapi);
    assert(apply_wsl_vaapi_reference_guard(vaapi,true));
    assert(get_output_opt_value(vaapi,{"-refs"}).value_or("")=="1");
    assert(!apply_wsl_vaapi_reference_guard(vaapi,true));
    for(const auto& codec:std::vector<std::string>{"h264_nvenc","h264_qsv","copy","libx264"}){
        auto other=original_vaapi;set_output_opt(other,{"-c:v"},"-c:v",codec);const auto before=other;
        assert(!apply_wsl_vaapi_reference_guard(other,true)&&other==before);
    }
    for(const auto& option:std::vector<std::string>{"-bf","-refs"}){
        auto other=original_vaapi;set_output_opt(other,{option},option,"2");const auto before=other;
        assert(!apply_wsl_vaapi_reference_guard(other,true)&&other==before);
    }
    Ini config;config.set("hardware","hardware_decode","true");
    PlatformInfo linux_platform{"linux-x64"},windows_platform{"windows-x64"};
    const std::optional<fs::path> local=fs::path("/media/completed.ts");
    assert(caption_tap_gpu_eligible(config,linux_platform,true,true,false,local));
    assert(!caption_tap_gpu_eligible(config,linux_platform,false,true,false,local));
    assert(!caption_tap_gpu_eligible(config,linux_platform,true,false,false,local));
    assert(!caption_tap_gpu_eligible(config,linux_platform,true,true,true,local));
    config.set("hardware","active_file_hardware_decode","true");
    assert(caption_tap_gpu_eligible(config,linux_platform,true,true,true,local));
    assert(!caption_tap_gpu_eligible(config,linux_platform,false,true,true,local));
    assert(!caption_tap_gpu_eligible(config,linux_platform,true,false,true,local));
    config.set("hardware","active_file_hardware_decode","false");
    assert(!caption_tap_gpu_eligible(config,windows_platform,true,true,false,local));
    config.set("hardware","windows_direct_hardware_decode","true");
    assert(caption_tap_gpu_eligible(config,windows_platform,true,true,false,local,true));
    assert(!caption_tap_gpu_eligible(config,windows_platform,true,true,false,local,false));
    assert(!caption_tap_gpu_eligible(config,windows_platform,true,true,true,local,true));
    config.set("hardware","active_file_hardware_decode","true");
    assert(!caption_tap_gpu_eligible(config,windows_platform,true,true,true,local,true));
    config.set("hardware","active_file_hardware_decode","false");
    for(const auto& source:std::vector<std::string>{"-","pipe:0","http://server/live"})
        assert(!caption_tap_gpu_eligible(config,linux_platform,true,true,false,fs::path(source)));
    assert(!caption_tap_gpu_eligible(config,linux_platform,true,true,false,std::nullopt));
    config.set("hardware","hardware_decode","false");
    assert(!caption_tap_gpu_eligible(config,linux_platform,true,true,false,local));
    config.set("hardware","hardware_decode","true");config.set("hardware","direct_hardware_decode","false");
    assert(!caption_tap_gpu_eligible(config,linux_platform,true,true,false,local));
    const std::string owner(32,'a');fs::create_directories(root/"push-control"/owner);
    PushRateBridge absent;assert(!absent.begin(root,owner,4000));
    atomic_write_text(root/"push-control"/owner/"authorized","1");
    PushRateBridge p;assert(p.begin(root,owner,4000));
    atomic_write_text(p.progress,"out_time_us=1000000\n");p.poll();assert(p.state=="ready");
    atomic_write_text(p.directory/"request",p.generation+" 1 2000\n");assert(p.poll()=="videorateadapt -2000");
    atomic_write_text(p.directory/"request",p.generation+" 1 2000\n");assert(p.poll().empty());
    p.observe("[h264_qsv @ 0] Reset TargetKbps: 2000 BRCParamMultiplier: 1\n");
    atomic_write_text(p.progress,"out_time_us=9000000\n");p.poll();assert(p.state=="pending"); // no mutation witness
    p.observe("SageTV videorateadapt encoder=h264_qsv old=4000000 new=2000000\n");
    p.observe("[h264_qsv @ 0] Reset TargetKbps: 2000 BRCParamMultiplier: 1\n");
    atomic_write_text(p.progress,"out_time_us=12000000\n");p.poll();assert(p.state=="applied"&&p.current==2000);
    p.last_change-=16000;
    atomic_write_text(p.directory/"request","other-generation 2 2500\n");assert(p.poll().empty());
    atomic_write_text(p.directory/"request",p.generation+" 2 4000\n");assert(p.poll().empty()); // bounded recovery
    atomic_write_text(p.directory/"request",p.generation+" 2 2500\n");assert(p.poll()=="videorateadapt 500");
    p.requested_at-=16000;p.poll();assert(p.state=="unconfirmed");
    atomic_write_text(p.directory/"request",p.generation+" 3 1000\n");assert(p.poll().empty());
    atomic_write_text(p.directory/"foreign-canary","preserve");
    p.stop();assert(p.state=="stopped");
    assert(!fs::exists(p.progress)&&!fs::exists(p.directory/"state"));
    assert(fs::exists(p.directory/"foreign-canary")&&fs::exists(root/"push-control"/owner/"authorized"));
    assert(!PushRateBridge::handle("../escape"));
    const std::string queued_owner(32,'c');fs::create_directories(root/"push-control"/queued_owner);
    atomic_write_text(root/"push-control"/queued_owner/"authorized","1");
    PushRateBridge queued;assert(queued.begin(root,queued_owner,4000));
    atomic_write_text(queued.progress,"out_time_us=1000000\n");queued.poll();
    queued.last_change=PushRateBridge::clock_ms();
    atomic_write_text(queued.directory/"request","foreign-generation 1 2000\n");
    assert(queued.poll().empty()&&!fs::exists(queued.directory/"request"));
    atomic_write_text(queued.directory/"request",queued.generation+" 1 5000\n");
    assert(queued.poll().empty()&&!fs::exists(queued.directory/"request"));
    atomic_write_text(queued.directory/"request",queued.generation+" 1 2000\n");
    assert(queued.poll().empty());
    assert(fs::exists(queued.directory/"request")); // cooldown must not silently lose an owned request
    assert(queued.id==0&&queued.current==4000&&queued.state=="ready");
    queued.last_change-=16000;
    assert(queued.poll()=="videorateadapt -2000");
    assert(!fs::exists(queued.directory/"request")&&queued.id==1);
    assert(queued.poll().empty());queued.stop();
    PushRateBridge n;n.encoder="h264_nvenc";assert(n.begin(root,owner,4000));
    atomic_write_text(n.progress,"out_time_us=1000000\n");n.poll();
    atomic_write_text(n.directory/"request",n.generation+" 1 2000\n");assert(n.poll()=="videorateadapt -2000");
    n.observe("[h264_nvenc @ 1] avg bitrate change: 4000000 -> 2000000\n[h264_nvenc @ 1] max bitrate change: 4000000 -> 2000000\n");
    atomic_write_text(n.progress,"out_time_us=4000000\n");n.poll();assert(n.state=="pending");
    n.observe("[h264_nvenc @ 1] SageTV videorateadapt encoder=h264_nvenc old=4000000 new=2000000\n");
    n.observe("[h264_nvenc @ 1] avg bitrate change: 4000000 -> 2000000\n");n.poll();assert(n.state=="pending");
    n.observe("[h264_nvenc @ 1] max bitrate change: 4000000 -> 2000000\n");
    atomic_write_text(n.progress,"out_time_us=7000000\n");n.poll();assert(n.state=="applied");
    n.observe("[h264_nvenc @ 1] failed to reconfigure nvenc: unsupported\n");n.poll();assert(n.state=="unconfirmed");n.stop();
    std::vector<std::string> two_outputs={"-i","fixture.ts","-c:v","h264_qsv","-b:v","4000000","-maxrate","4000000","-bufsize","4000000","-f","mpegts","-","-map","0:v:0?","-c:v","copy","-an","-f","mpegts","udp://127.0.0.1:31920"};
    apply_owned_push_startup_rate(two_outputs,1000);
    const auto primary=std::find(two_outputs.begin(),two_outputs.end(),"-");assert(primary!=two_outputs.end());
    for(const auto& option:std::vector<std::string>{"-b:v","-maxrate","-bufsize"}){
        auto at=std::find(two_outputs.begin(),two_outputs.end(),option);assert(at<primary&&*(at+1)=="1000000");
        assert(std::find(primary+1,two_outputs.end(),option)==two_outputs.end());
    }
    assert(two_outputs.back()=="udp://127.0.0.1:31920");
    assert(owned_push_source_identity("pipe:0",false).empty());assert(owned_push_source_identity("-",false).empty());
    atomic_write_text(root/"local-source.ts","fixture");
    assert(owned_push_source_identity(root/"local-source.ts",true).empty());
    assert(!push_rate_source_qualified("linux-x64",true));
    assert(push_rate_source_qualified("windows-x64",true));
    assert(push_rate_source_qualified("linux-x64",false));
    assert(owned_push_rate_source_identity("pipe:0",true).empty());
    const auto growing_key=owned_push_rate_source_identity(root/"local-source.ts",true);
    assert(PushRateBridge::source_key(growing_key));
    assert(growing_key!=owned_push_rate_source_identity(root/"local-source.ts",false));
    atomic_write_text(root/"local-source.ts","appended fixture");
    assert(growing_key!=owned_push_rate_source_identity(root/"local-source.ts",true));
    const auto actual_key=owned_push_source_identity(root/"local-source.ts",false);assert(PushRateBridge::source_key(actual_key));
    assert(actual_key==owned_push_source_identity(root/"local-source.ts",false));
    // Policy is optional and source-scoped; never inherit another recording.
    const std::string newowner(32,'b'),source(16,'a'),different(16,'b');
    const auto parent=root/"push-control"/newowner;fs::create_directory(parent);
    atomic_write_text(parent/"authorized","1");atomic_write_text(parent/"startup-policy","1 250 4000 1000");
    auto now=[](){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();};
    auto start=[&](const std::string& key,int expected){PushRateBridge candidate;assert(candidate.begin(root,newowner,4000,key,true));assert(candidate.current==expected&&candidate.ceiling==4000);assert(trim(read_text_file(candidate.directory/"source"))==key);candidate.stop();};
    start(source,1000);
    atomic_write_text(parent/"restart-memory","1 "+source+" 1-1 300 400 "+std::to_string(now()));start(source,300);
    atomic_write_text(parent/"restart-memory","1 "+source+" 1-1 3000 3000 "+std::to_string(now()));start(source,3000);
    atomic_write_text(parent/"restart-memory","1 "+source+" 1-1 3000 3000 "+std::to_string(now()-130000));start(source,1000);
    atomic_write_text(parent/"restart-memory","1 "+source+" 1-1 300 400 "+std::to_string(now()-130000));start(source,300);
    atomic_write_text(parent/"restart-memory","1 "+source+" 1-1 3000 3000 "+std::to_string(now()+5000));start(source,1000);
    atomic_write_text(parent/"restart-memory","1 "+source+" 1-1 300 400 "+std::to_string(now()+5000));start(source,300);
    start(different,1000);
    atomic_write_text(parent/"restart-memory","foreign-canary");
    PushRateBridge invalid;assert(!invalid.begin(root,newowner,4000,source,true));assert(trim(read_text_file(parent/"restart-memory"))=="foreign-canary");
    fs::remove(parent/"restart-memory");
    atomic_write_text(parent/"startup-policy","1 3000 4000 3000");start(source,3000);
    atomic_write_text(parent/"startup-policy","1 5000 4000 5000");assert(!invalid.begin(root,newowner,4000,source,true));
    PushRateBridge old;assert(old.begin(root,newowner,4000));assert(old.current==4000);old.stop();
    std::cout<<"PASS negotiated Push seed/healthy and pressure memory/age/new-source/floor/old/invalid-file guards\n";
    PushRateBridge amf;amf.encoder="h264_amf";assert(amf.begin(root,owner,4000));
    atomic_write_text(amf.progress,"out_time_us=1000000\n");amf.poll();
    atomic_write_text(amf.directory/"request",amf.generation+" 1 2000\n");assert(amf.poll()=="videorateadapt -2000");
    amf.observe("[h264_amf @ 1] SageTV AMF rate properties target=2000000 peak=2000000\n");
    atomic_write_text(amf.progress,"out_time_us=4000000\n");amf.poll();assert(amf.state=="pending");
    amf.observe("[h264_amf @ 1] SageTV videorateadapt encoder=h264_amf old=4000000 new=2000000\n");
    amf.observe("[h264_amf @ 1] SageTV AMF rate properties target=2000000 peak=4000000\n");amf.poll();assert(amf.state=="pending");
    amf.observe("[h264_amf @ 1] SageTV AMF rate properties target=2000000 peak=2000000\n");
    atomic_write_text(amf.progress,"out_time_us=7000000\n");amf.poll();assert(amf.state=="applied");
    amf.observe("[h264_amf @ 1] SageTV AMF bitrate property update failed\n");amf.poll();assert(amf.state=="unconfirmed");amf.stop();
    PushRateBridge vabridge;vabridge.encoder="h264_vaapi";assert(vabridge.begin(root,owner,4000));
    atomic_write_text(vabridge.progress,"out_time_us=1000000\n");vabridge.poll();
    atomic_write_text(vabridge.directory/"request",vabridge.generation+" 1 2000\n");assert(vabridge.poll()=="videorateadapt -2000");
    vabridge.observe("[h264_vaapi @ 1] SageTV VAAPI rate submitted target=2000000\n");
    atomic_write_text(vabridge.progress,"out_time_us=4000000\n");vabridge.poll();assert(vabridge.state=="pending");
    vabridge.observe("[h264_vaapi @ 1] SageTV videorateadapt encoder=h264_vaapi old=4000000 new=2000000\n");
    vabridge.observe("[h264_vaapi @ 1] SageTV VAAPI rate submitted target=20000000\n");vabridge.poll();assert(vabridge.state=="pending");
    vabridge.observe("[h264_vaapi @ 1] SageTV VAAPI rate submitted target=2000000\n");
    atomic_write_text(vabridge.progress,"out_time_us=7000000\n");vabridge.poll();assert(vabridge.state=="applied");
    vabridge.observe("[h264_vaapi @ 1] Failed to render parameter buffer\n");vabridge.poll();assert(vabridge.state=="unconfirmed");vabridge.stop();
    assert(wsl_d3d12_adapter_name("[VAAPI] VAAPI driver: Mesa Gallium driver 26.2.4 for D3D12 (Radeon RX 5500).\n")=="Radeon RX 5500");
    assert(wsl_d3d12_adapter_name("[VAAPI] VAAPI driver: Mesa Gallium driver 26.2.4 for D3D12 (Intel(R) UHD Graphics 770).\n")=="Intel(R) UHD Graphics 770");
    assert(wsl_d3d12_adapter_name("no VAAPI driver available").empty());
    assert(vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.4-1ubuntu1~26.04.1 for D3D12 (AMD Radeon RX 5500)."));
    assert(!vaapi_rate_profile_qualified(false,"Mesa Gallium driver 26.2.4-1ubuntu1~26.04.1 for D3D12 (AMD Radeon RX 5500)."));
    assert(!vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.5-1 for D3D12 (AMD Radeon RX 5500)."));
    assert(!vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.4-1 for D3D12 (NVIDIA RTX 2060)."));
    for(const auto& card:{"Intel(R) UHD Graphics 770","Intel(R) Arc(TM) A750 Graphics"}) {
        const auto profile=std::string("Mesa Gallium driver 26.2.4 for D3D12 (")+card+").";
        assert(!vaapi_rate_profile_qualified(true,profile));
        assert(vaapi_rate_profile_qualified(true,profile,true));
        assert(!vaapi_rate_profile_qualified(false,profile,true));
    }
    assert(!vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.4-1 for D3D12 (Intel(R) Arc(TM) A770 Graphics).",true));
    assert(!vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.5-1 for D3D12 (Intel(R) UHD Graphics 770).",true));
    const std::string intel_digest="127a643e020a0f9bcbfd42f868d9d7cd4c3199af44ee497b9ff9bee45164320a";
    assert(intel_vaapi_rate_patch_identity(intel_digest,true,true,true));
    assert(!intel_vaapi_rate_patch_identity("unqualified-library",true,true,true));
    assert(!intel_vaapi_rate_patch_identity(intel_digest,false,true,true));
    assert(!intel_vaapi_rate_patch_identity(intel_digest,true,false,true));
    assert(!intel_vaapi_rate_patch_identity(intel_digest,true,true,false));
    const std::string native_rx="Mesa Gallium driver 26.2.4-1ubuntu1~26.04.1 for AMD Radeon RX 5500 (radeonsi, navi14, ACO, DRM 3.64, 7.0.0-44-generic).";
    assert(vaapi_rate_profile_qualified(false,native_rx));
    assert(!vaapi_rate_profile_qualified(true,native_rx));
    auto newer_kernel=native_rx;newer_kernel.replace(newer_kernel.find("7.0.0-44"),8,"7.0.0-45");
    assert(!vaapi_rate_profile_qualified(false,newer_kernel));
    auto other_card=native_rx;other_card.replace(other_card.find("RX 5500"),7,"RX 6600");
    assert(!vaapi_rate_profile_qualified(false,other_card));
    assert(!runtime_rate_encoder_qualified("linux-x64","h264_vaapi"));
    assert(runtime_rate_encoder_qualified("linux-x64","h264_vaapi",false,true));
    assert(!runtime_rate_encoder_qualified("windows-x64","h264_vaapi",false,true));
    const auto rateproof=root/"profile-proof";
    atomic_write_text(rateproof,"1");assert(vaapi_rate_cached(rateproof));
    atomic_write_text(rateproof,"11");assert(!vaapi_rate_cached(rateproof));
    atomic_write_text(rateproof,std::string(20,'1'));assert(!vaapi_rate_cached(rateproof));
    fs::remove(rateproof);fs::create_symlink(root/"unrelated",rateproof);assert(!vaapi_rate_cached(rateproof));fs::remove(rateproof);
    const auto key1=vaapi_rate_cache_file(root/"fake-engine");
    {std::ofstream marker(root/"ffmpeg.real.ini");marker<<"logging=changed";}
    // Unrelated copied-INI/logging changes must not lose the physical encoder
    // proof; selected device, driver and adapter flags are keyed above.
    assert(vaapi_rate_cache_file(root/"fake-engine")==key1);
#ifndef _WIN32
    for(const auto& flag:{"D3D12_MPEG2_EXPERIMENTAL","D3D12_VIDEO_ENCODE_SINGLE_LIST","D3D12_CQP_INITIAL_STATE","D3D12_H264_CBR_CHANGE_AT_IDR"}) {
        const char* original=std::getenv(flag);const std::string saved=original?original:"";const bool present=original;
        unsetenv(flag);const auto before=vaapi_rate_cache_file(root/"fake-engine");
        setenv(flag,"1",1);assert(vaapi_rate_cache_file(root/"fake-engine")!=before);
        if(present)setenv(flag,saved.c_str(),1);else unsetenv(flag);
    }
#endif
    std::cout<<"PASS generation custody, duplicate/stale, bounds, qualified native+progress ACK, ambiguous timeout hold\n";
}
