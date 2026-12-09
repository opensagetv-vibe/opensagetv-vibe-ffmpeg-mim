#define main mim_entrypoint_for_test
#include "../sagetv_ffmpeg_mim.cpp"
#undef main
#include <cassert>

// Exact native policy, deterministic fake encoder: not physical GPU proof.
int main(int argc,char** argv) {
    assert(argc==2);const fs::path root=fs::absolute(argv[1]);
    assert(!fs::exists(root));fs::create_directories(root);
    const auto engine=root/"fake-engine";
    {std::ofstream f(engine);f<<"#!/bin/sh\nprintf ' V..... h264_amf\\n V..... libx264\\n'\n";}
    fs::permissions(engine,fs::perms::owner_all);
    Ini ini;Logger log;
    ini.set("general","enabled","true");ini.set("hardware","backend","amf");
    ini.set("hardware","preflight_hardware_encode","false");
    ini.set("hardware","hardware_decode","false");
    ini.set("hardware","direct_hardware_decode","false");
    ini.set("video","preset","auto");ini.set("video","preset_amf","speed");
    auto run=[&](const std::vector<std::string>& args,const std::string& platform="windows-x64") {
        bool control=false,active=false;std::optional<fs::path> input;std::string backend;
        return rewrite_args(ini,PlatformInfo{platform},root,engine,engine,args,log,control,active,input,backend);
    };
    auto filter=[](const std::vector<std::string>& args){return get_output_opt_value(args,{"-vf","-filter:v"}).value_or("");};
    for(const auto& scope:{"legacy","direct"})for(const auto& policy:{"auto","on","off"})for(bool scaled:{false,true}) {
        ini.set("filters","deinterlace",policy);
        std::vector<std::string> args={"-stdinctrl","-i","fixture.ts","-c:v","mpeg4","-deinterlace","-f","mpegts"};
        if(std::string(scope)=="direct")args.insert(args.end(),{"-sagetvdirect","-sagetvdeinterlace",policy});
        if(scaled)args.insert(args.end(),{"-s","640x360"});
        args.push_back("-");auto result=run(args);
        assert(get_output_opt_value(result,{"-c:v"})=="h264_amf");
        assert(!find_opt(result,{"-preset"}) && get_output_opt_value(result,{"-quality"})=="speed");
        if(std::string(policy)=="off")assert(filter(result).empty());
        else {assert(filter(result).find("yadif")!=std::string::npos);assert((filter(result).find("scale=w=640:h=360")!=std::string::npos)==scaled);}
        auto explicit_args=args;explicit_args.insert(explicit_args.end(),{"-vf","hflip"});
        assert(filter(run(explicit_args))=="hflip");
        auto surfaces=args;surfaces.insert(surfaces.begin(),{"-hwaccel_output_format","d3d11"});
        assert(filter(run(surfaces)).empty());
        assert(filter(run(args,"linux-x64")).empty()); // Other platform unchanged.
    }
    assert(filter(run({"-i","fixture.ts","-c:v","copy","-f","mpegts","-"})).empty());
    ini.set("stdinctrl","runtime_bitrate_control","true");
    std::vector<std::string> rate={"-stdinctrl","-sagetvruntimebitrate","-i","fixture.ts","-c:v","mpeg4","-b:v","4000k","-f","mpegts","-"};
    assert(!has_flag(run(rate),"-sagetvamfratectrl")); // Old engine keeps fixed playback.
    assert(!runtime_rate_encoder_qualified("windows-x64","h264_amf"));
    assert(runtime_rate_encoder_qualified("windows-x64","h264_amf",true));
    assert(!runtime_rate_encoder_qualified("linux-x64","h264_amf",true));
    assert(!runtime_rate_encoder_qualified("windows-x64","hevc_amf",true));
    {std::ofstream f(engine);f<<"#!/bin/sh\ncase \" $* \" in *' -h full '*) echo '-sagetvamfratectrl';; *) printf ' V..... h264_amf\\n V..... libx264\\n';; esac\n";}
    auto qualified=run(rate);assert(has_flag(qualified,"-sagetvamfratectrl"));
    assert(get_output_opt_value(qualified,{"-rc"})=="cbr");
    assert(get_output_opt_value(qualified,{"-usage"})=="lowlatency");
    assert(get_output_opt_value(qualified,{"-forced_idr"})=="1");
    assert(!has_flag(qualified,"-bitrate_limit")&&!has_flag(qualified,"-look_ahead"));
    assert(get_output_opt_value(qualified,{"-maxrate"})=="4000k");
    assert(!has_flag(run(rate,"linux-x64"),"-sagetvamfratectrl"));
    std::cout<<"PASS native AMF system-frame Auto/On/Off, scale, caller/surface/Copy/Linux guards and quality option\n";
}
