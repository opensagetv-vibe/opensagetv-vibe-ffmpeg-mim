#define main mim_program_main
#include "../sagetv_ffmpeg_mim.cpp"
#undef main
#include <cassert>
int main(int argc,char** argv){
    assert(argc==2);fs::path status=argv[1];fs::create_directories(status);
    auto source=status/"fixture.ts";atomic_write_text(source,"fixture");
    const std::string owner(32,'a');auto root=status/"push-control"/owner;
    fs::create_directories(root);
    const std::vector<std::string> original={"-i",source.string(),"-map","0:0","-map","0:1","-f","mpegts","-","-map","0:0","-f","mpegts","pipe:3"};
    auto args=original;assert(!apply_owned_push_audio(status,owner,source,args));
    atomic_write_text(root/"authorized","1");
    assert(apply_owned_push_audio(status,owner,source,args)&&args==original);
    atomic_write_text(root/"audio-selection","1\n"+fs::canonical(source).string()+"\n1\n");
    assert(apply_owned_push_audio(status,owner,source,args));
    assert(args[3]=="0:0"&&args[5]=="0:a:1"&&args[10]=="0:0");
    auto subtitles=original;
    subtitles.insert(subtitles.begin()+2,{"-map","0:s?"});
    assert(apply_owned_push_audio(status,owner,source,subtitles));
    assert(subtitles[3]=="0:s?"&&subtitles[5]=="0:0"&&subtitles[7]=="0:a:1"&&subtitles[12]=="0:0");
    for(const auto& extra:std::vector<std::string>{"0:2","0:a?","[unknown]"}){
        auto unknown=original;unknown.insert(unknown.begin()+2,{"-map",extra});const auto before=unknown;
        assert(!apply_owned_push_audio(status,owner,source,unknown)&&unknown==before);
    }
    auto minimal=std::vector<std::string>{"-i",source.string(),"-f","mpegts","-"};
    assert(apply_owned_push_audio(status,owner,source,minimal));
    assert(std::count(minimal.begin(),minimal.end(),"-map")==2);
    assert(std::count(minimal.begin(),minimal.end(),"0:a:1")==1);
    for(auto record:std::vector<std::string>{"2\n"+source.string()+"\n1\n","1\n"+source.string()+"\n128\n","1\n"+source.string()+"\n-1\n","1\n"+source.string()+"\n1\nextra\n"}){
        atomic_write_text(root/"audio-selection",record);args=original;
        assert(!apply_owned_push_audio(status,owner,source,args)&&args==original);
    }
    atomic_write_text(root/"audio-selection","1\n/another/source.ts\n1\n");args=original;
    assert(apply_owned_push_audio(status,owner,source,args)&&args==original);
    fs::remove(root/"audio-selection");fs::create_symlink(source,root/"audio-selection");
    assert(!apply_owned_push_audio(status,owner,source,args));
    std::cout<<"PASS exact-source/one-audio/video-caption preservation/defaults/foreign/invalid/symlink guards\n";
}
