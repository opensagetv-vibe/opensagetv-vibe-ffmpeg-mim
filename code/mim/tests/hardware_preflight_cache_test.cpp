#define main mim_entrypoint_for_test
#include "../sagetv_ffmpeg_mim.cpp"
#undef main
#include <cassert>

// A deterministic stand-in encoder, never a claim of physical GPU support.
static fs::path positive(const Ini& ini,const fs::path& engine,const fs::path& cache,
                         const std::string& backend="qsv",const std::string& encoder="h264_qsv") {
    std::string key=engine.string()+":"+file_stamp(engine)+":"+backend+":"+encoder;
#ifndef _WIN32
    key+=":"+trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
#endif
    return cache/("preflight-"+hex64(fnv1a64(key))+".ok");
}
int main(int argc,char** argv) {
    assert(wsl2_gpu_bridge_candidate("6.18.58.1-Microsoft-standard-WSL2",true));
    assert(!wsl2_gpu_bridge_candidate("6.18.58.1-Microsoft-standard-WSL2",false));
    assert(!wsl2_gpu_bridge_candidate("6.8.0-generic",true));
    assert(!wsl2_gpu_bridge_candidate("Microsoft-WSL",true));
    assert(!wsl2_gpu_bridge_candidate("WSL2",true));
    assert(linux_auto_gpu_candidate("nvenc",false,false,false,true,false));
    assert(!linux_auto_gpu_candidate("nvenc",false,false,false,false,true));
    assert(linux_auto_gpu_candidate("nvenc",false,false,true,false,false));
    assert(linux_auto_gpu_candidate("vaapi",false,false,false,true,true));
    assert(!linux_auto_gpu_candidate("vaapi",false,false,false,true,false));
    assert(!linux_auto_gpu_candidate("qsv",false,false,false,true,true));
    assert(linux_auto_gpu_candidate("qsv",true,false,false,false,false));
    assert(linux_auto_gpu_candidate("vaapi",true,false,false,false,false));
    assert(linux_auto_gpu_candidate("vaapi",false,true,false,false,false));
    assert(!linux_auto_gpu_candidate("amf",true,true,true,true,true));
    assert(argc==2);const fs::path root=fs::absolute(argv[1]);
    assert(!fs::exists(root));fs::create_directories(root);
    const auto engine=root/"fake-encoder";const auto cache=root/"cache";
    fs::create_directories(cache);
    {std::ofstream f(engine);f<<"#!/bin/sh\nprintf 'probe\\n' >> \"$0.calls\"\nprintf '%s\\n' \"$@\" > \"$0.last-args\"\nexit 0\n";}
    fs::permissions(engine,fs::perms::owner_all);
    Ini ini;Logger log;
    auto good=positive(ini,engine,cache);
    {std::ofstream f(good);f<<"owned successful probe\n";}
    fs::last_write_time(good,fs::file_time_type::clock::now()-std::chrono::hours(24*30));
    assert(hardware_encode_preflight(ini,engine,cache,log,"qsv","h264_qsv"));
    assert(!fs::exists(engine.string()+".calls")); // No timer-expiry probe.
    const auto unrelated=positive(ini,engine,cache,"nvenc","h264_nvenc");
    {std::ofstream f(unrelated);f<<"unrelated\n";}
    quarantine_runtime_backend(ini,engine,cache,log,"qsv","h264_qsv",17);
    assert(!fs::exists(good)); // Regression: old implementation retains this.
    assert(fs::exists(unrelated));
    assert(runtime_backend_quarantined(ini,engine,cache,log,"qsv","h264_qsv"));
#ifndef _WIN32
    Ini other=ini;other.set("hardware","linux_render_device","/dev/dri/renderD129");
    assert(!runtime_backend_quarantined(other,engine,cache,log,"qsv","h264_qsv"));
#endif
    ini.set("hardware","runtime_failure_quarantine_seconds","0");
    assert(!runtime_backend_quarantined(ini,engine,cache,log,"qsv","h264_qsv"));
#ifndef _WIN32
    assert(hardware_encode_preflight(ini,engine,cache,log,"qsv","h264_qsv"));
    assert(fs::exists(good));
    auto probes=[&](){std::ifstream f(engine.string()+".calls");std::string line;int n=0;while(std::getline(f,line))++n;return n;};
    assert(probes()==1);
    ini.set("session","video_bitrate_kbps","750");
    assert(hardware_encode_preflight(ini,engine,cache,log,"qsv","h264_qsv")&&probes()==1);
    ini.set("hardware","runtime_failure_quarantine","false");
    quarantine_runtime_backend(ini,engine,cache,log,"qsv","h264_qsv",17);
    assert(!fs::exists(good)); // Disabling negative quarantine must not retain a false success.
    assert(hardware_encode_preflight(ini,engine,cache,log,"qsv","h264_qsv")&&probes()==2);
    Ini changed=ini;changed.set("hardware","linux_render_device","/dev/dri/renderD129");
    assert(hardware_encode_preflight(changed,engine,cache,log,"qsv","h264_qsv")&&probes()==3);
    assert(fs::exists(good));
    assert(hardware_encode_preflight(ini,engine,cache,log,"qsv","hevc_qsv")&&probes()==4);
    {std::ofstream f(engine,std::ios::app);f<<"# new engine revision\n";}
    assert(hardware_encode_preflight(ini,engine,cache,log,"qsv","h264_qsv")&&probes()==5);
#endif
    assert(hardware_preflight_input("nvenc")=="color=black:size=320x180:rate=1");
    assert(hardware_preflight_input("vaapi",true)=="color=black:size=320x180:rate=1");
    assert(hardware_preflight_input("vaapi",false)=="color=black:size=320x180:rate=1");
    for(const std::string backend:{"qsv","amf","d3d12va"})
        assert(hardware_preflight_input(backend)=="color=black:size=64x64:rate=1");
    for(const std::string backend:{"qsv","amf","d3d12va"})
        assert(hardware_preflight_input(backend,true)=="color=black:size=64x64:rate=1");
    for(const std::string backend:{"amf","d3d12va"})
        assert(hardware_preflight_input(backend,false,true)=="color=black:size=320x180:rate=1");
    for(const std::string backend:{"qsv","software"})
        assert(hardware_preflight_input(backend,false,true)=="color=black:size=64x64:rate=1");
    assert(hardware_preflight_input("nvenc",false,true)=="color=black:size=320x180:rate=1");
#ifndef _WIN32
    fs::remove(unrelated);
    assert(hardware_encode_preflight(ini,engine,cache,log,"nvenc","h264_nvenc"));
    std::ifstream argv_file(engine.string()+".last-args");
    const std::string captured((std::istreambuf_iterator<char>(argv_file)),{});
    assert(captured.find("color=black:size=320x180:rate=1")!=std::string::npos);
    assert(captured.find("color=black:size=64x64:rate=1")==std::string::npos);
#endif
    std::cout<<"PASS hardware cache age/rate/device/engine/codec/failure/fresh-probe/quarantine isolation and NVENC valid probe dimensions\n";
}
