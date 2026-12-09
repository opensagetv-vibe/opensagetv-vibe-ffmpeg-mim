#define main mim_program_main
#include "../sagetv_ffmpeg_mim.cpp"
#undef main
#include <cassert>
int main(int argc,char** argv){
    assert(argc==2);fs::path root=argv[1];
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
    assert(vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.4-1ubuntu1~26.04.1 for D3D12 (AMD Radeon RX 5500)."));
    assert(!vaapi_rate_profile_qualified(false,"Mesa Gallium driver 26.2.4-1ubuntu1~26.04.1 for D3D12 (AMD Radeon RX 5500)."));
    assert(!vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.5-1 for D3D12 (AMD Radeon RX 5500)."));
    assert(!vaapi_rate_profile_qualified(true,"Mesa Gallium driver 26.2.4-1 for D3D12 (NVIDIA RTX 2060)."));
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
    {std::ofstream marker(root/"ffmpeg.real.ini");marker<<"hardware=changed";}
    assert(vaapi_rate_cache_file(root/"fake-engine")!=key1);
    std::cout<<"PASS generation custody, duplicate/stale, bounds, qualified native+progress ACK, ambiguous timeout hold\n";
}
