// Optional plugin-owned continuous-Push mailbox. No listener, process lookup,
// shell command, shared INI edit or alternate media transport. The public owner
// handle travels in a stock named quality profile; HTTP credentials never do.
// Each invocation creates a fresh generation. Old requests cannot cross seeks.
struct PushRateBridge {
    fs::path directory, progress;
    std::string generation, state="warming-up", pending_line, encoder="h264_qsv";
    bool nvenc_average=false;
    long long id=0, current=0, target=0, ceiling=0, reset_progress=0;
    long long requested_at=0, last_change=0, published_at=0;
    bool mutation=false, reset=false, active=false;
    bool startup_memory_clock_rollback=false;
#ifdef _WIN32
    HANDLE alive=INVALID_HANDLE_VALUE;
#endif
    static long long clock_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count(); }
    static bool handle(const std::string& value) {
        return value.size()==32 && value.find_first_not_of("0123456789abcdef")==std::string::npos;
    }
    static bool source_key(const std::string& value){return value.size()==16&&value.find_first_not_of("0123456789abcdef")==std::string::npos;}
    static bool bounded_file(const fs::path& path,size_t limit){std::error_code ec;return !fs::is_symlink(path,ec)&&fs::is_regular_file(path,ec)&&fs::file_size(path,ec)<=limit&&!ec;}
    bool begin(const fs::path& root,const std::string& owner,int maximum,const std::string& source="",bool startup=false) {
        if(!handle(owner)||maximum<250||maximum>50000) return false;
        fs::path parent=root/"push-control"/owner;
        std::error_code ec;
        if(fs::is_symlink(root,ec)||fs::is_symlink(root/"push-control",ec)||fs::is_symlink(parent,ec)||
           fs::is_symlink(parent/"authorized",ec)||!fs::is_regular_file(parent/"authorized",ec))return false;
        generation=std::to_string(current_process_id())+"-"+std::to_string(clock_ms());
        directory=parent/generation;
        if(!fs::create_directory(directory,ec)||ec)return false;
#ifdef _WIN32
        // A stock seek may terminate MIM without C++ cleanup. Kernel-owned
        // delete-on-close custody prevents a dead generation remaining eligible.
        const auto marker=directory/"alive";
        if(!atomic_write_text(marker,"1")){fs::remove(directory,ec);return false;}
        alive=CreateFileW(marker.wstring().c_str(),GENERIC_READ|DELETE,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if(alive==INVALID_HANDLE_VALUE){fs::remove(marker,ec);fs::remove(directory,ec);return false;}
#endif
        progress=directory/"progress";current=target=ceiling=maximum;active=true;
        // Only the explicitly negotiated owner may select a conservative seed.
        // Java owns policy; this code only validates bounded source-qualified
        // memory before any media is exposed. No new encoder, seek or clock.
        if(startup){
            auto refuse=[&](){active=false;
#ifdef _WIN32
                if(alive!=INVALID_HANDLE_VALUE){CloseHandle(alive);alive=INVALID_HANDLE_VALUE;}
#endif
                fs::remove(directory,ec);return false;};
            if(!source_key(source)||!bounded_file(parent/"startup-policy",80))return refuse();
            std::ifstream policy(parent/"startup-policy");int revision=0,minimum=0,cap=0,seed=0;std::string extra;
            policy>>revision>>minimum>>cap>>seed;
            if(policy&&!(policy>>extra)&&revision==1&&minimum>=250&&minimum<=seed&&seed<=maximum&&cap==maximum){
                current=target=seed;
                if(fs::is_symlink(parent/"restart-memory",ec)||fs::exists(parent/"restart-memory",ec)&&!bounded_file(parent/"restart-memory",256))return refuse();
                if(bounded_file(parent/"restart-memory",256)){
                    std::ifstream memory(parent/"restart-memory");std::string key,gen;long long updated=0,safe=0,confirmed=0;int rev=0;
                    memory>>rev>>key>>gen>>safe>>confirmed>>updated;
                    const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                    if(!memory||(memory>>extra)||rev!=1||!source_key(key)||gen.empty()||gen.size()>40||gen.find_first_not_of("0123456789-")!=std::string::npos||
                       safe<minimum||safe>maximum||confirmed<minimum||confirmed>maximum||safe>confirmed||updated<=0)return refuse();
                    // Wall time can move backward (observed during WSL host
                    // synchronization). Valid owner/source memory from the
                    // apparent future is stale, not permission to stop all
                    // video. Keep the conservative seed or lower safe rate;
                    // never inherit a higher rate without a valid age.
                    startup_memory_clock_rollback=updated>now;
                    if(key==source)current=target=updated<=now&&now-updated<=120000?safe:std::min<long long>(seed,safe);
                }
                if(!atomic_write_text(parent/"restart-memory","1 "+source+" "+generation+" "+std::to_string(current)+" "+std::to_string(current)+" "+
                    std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())+"\n"))return refuse();
                if(!atomic_write_text(directory/"source",source+"\n"))return refuse();
            }else return refuse();
        }
        publish();return true;
    }
    void publish() {
        if(!active)return;
        atomic_write_text(directory/"state",generation+" "+state+" "+std::to_string(id)+" "+
            std::to_string(current)+" "+std::to_string(target)+" "+std::to_string(ceiling)+"\n");
        published_at=clock_ms();
    }
    long long produced() const {
        std::ifstream in(progress);std::string line;long long value=0;
        in.seekg(0,std::ios::end);auto size=in.tellg();
        if(size<0)return 0;
        in.seekg(std::max<std::streamoff>(0,(std::streamoff)size-16384));
        while(std::getline(in,line))if(line.rfind("out_time_us=",0)==0)
            value=std::max(value,parse_ll(line.substr(12),0)/1000);
        return value;
    }
    void observe(const std::string& bytes) {
        if(!active)return;
        pending_line+=bytes;size_t end;
        while((end=pending_line.find_first_of("\r\n"))!=std::string::npos) {
            const auto line=pending_line.substr(0,end);pending_line.erase(0,end+1);
            if(line.find("Error during resetting")!=std::string::npos||line.find("Error during encoding")!=std::string::npos||line.find("Failed to render parameter buffer")!=std::string::npos||line.find("SageTV VAAPI native rate requires bounded CBR")!=std::string::npos||line.find("failed to reconfigure nvenc")!=std::string::npos||line.find("SageTV AMF bitrate property update failed")!=std::string::npos)state="unconfirmed";
            if(state!="pending")continue;
            if(line.find("SageTV videorateadapt encoder="+encoder+" ")!=std::string::npos &&
               line.size()>=std::to_string(target*1000).size()+4 &&
               line.rfind("new="+std::to_string(target*1000))==line.size()-4-std::to_string(target*1000).size())mutation=true;
            if(encoder=="h264_nvenc"&&mutation&&line.find("[h264_nvenc @")!=std::string::npos) {
                const auto suffix=" -> "+std::to_string(target*1000);
                const bool exact=line.size()>=suffix.size()&&line.compare(line.size()-suffix.size(),suffix.size(),suffix)==0;
                if(exact&&line.find("avg bitrate change: ")!=std::string::npos)nvenc_average=true;
                if(exact&&nvenc_average&&line.find("max bitrate change: ")!=std::string::npos){reset=true;reset_progress=produced();}
            }
            const auto pos=line.find("TargetKbps: ");
            if(encoder=="h264_vaapi"&&mutation&&line.find("[h264_vaapi @")!=std::string::npos&&
               line.size()>=std::to_string(target*1000).size()&&
               line.rfind("SageTV VAAPI rate submitted target="+std::to_string(target*1000))==line.size()-std::string("SageTV VAAPI rate submitted target=").size()-std::to_string(target*1000).size()){
                reset=true;reset_progress=produced();
            }
            if(encoder=="h264_amf"&&mutation&&line.find("[h264_amf @")!=std::string::npos&&
               line.find("SageTV AMF rate properties target="+std::to_string(target*1000)+" peak="+std::to_string(target*1000))!=std::string::npos&&
               line.size()>=std::to_string(target*1000).size()&&line.rfind(std::to_string(target*1000))==line.size()-std::to_string(target*1000).size()){
                reset=true;reset_progress=produced();
            }
            if(mutation&&line.find("[h264_qsv @")!=std::string::npos&&line.find("Reset ")!=std::string::npos&&pos!=std::string::npos) {
                std::istringstream number(line.substr(pos+12));long long kbps=0;number>>kbps;
                const auto mult=line.find("BRCParamMultiplier: ");long long multiplier=1;
                if(mult!=std::string::npos){std::istringstream n(line.substr(mult+20));n>>multiplier;}
                if(kbps*std::max(1LL,multiplier)==target){reset=true;reset_progress=produced();}
            }
        }
        if(pending_line.size()>16384)pending_line.clear();
    }
    // Return at most ONE validated existing engine command. A duplicate/stale
    // request never repeats a delta. No retry follows an ambiguous write/ACK.
    std::string poll() {
        if(!active)return "";
        const auto now=clock_ms(),position=produced();
        if(state=="warming-up"&&position>0)state="ready";
        if(state=="pending") {
            if(now-requested_at>15000)state="unconfirmed";
            else if(reset&&position>reset_progress+2000){current=target;state="applied";}
        }
        std::string command;
        auto request=directory/"request";std::error_code ec;
        if(fs::is_regular_file(request,ec)&&!fs::is_symlink(request,ec)&&fs::file_size(request,ec)<=160) {
            std::ifstream input(request);std::string gen,extra;long long next=0,kbps=0;
            input>>gen>>next>>kbps;bool exact=!(input>>extra);
            input.close();
            const bool eligible=exact&&gen==generation&&next>id&&next<=9007199254740991LL&&
               (state=="ready"||state=="applied")&&kbps>=250&&kbps<=ceiling&&kbps!=current&&
               (kbps<current||kbps<=current*5/4);
            // Java and native clocks/cooldowns are independent. Keep one
            // validated generation-owned request until the native cooldown
            // ends; silently consuming it would strand Java in pending.
            // Invalid/stale/duplicate requests still retire immediately.
            const bool deferred=eligible&&last_change&&now-last_change<15000;
            if(!deferred)fs::remove(request,ec);
            if(eligible&&!deferred) {
                id=next;target=kbps;requested_at=last_change=now;mutation=reset=nvenc_average=false;state="pending";
                command="videorateadapt "+std::to_string(target-current);
            }
        }
        if(now-published_at>=1000||!command.empty())publish();
        return command;
    }
    void stop() {
        if(!active)return;
        state="stopped";publish();active=false;
#ifdef _WIN32
        if(alive!=INVALID_HANDLE_VALUE){CloseHandle(alive);alive=INVALID_HANDLE_VALUE;}
#endif
        // The encoder has exited and closed its progress file. Retire only
        // exact files in this freshly created generation; never recurse or
        // remove another generation/unknown content. Preserve symlinks.
        std::error_code ec;
        if(fs::is_symlink(directory,ec))return;
        for(const auto& filename:std::vector<std::string>{"progress","state","source","request","request-new",
                "state.tmp-"+std::to_string(current_process_id())}) {
            const auto path=directory/filename;
            if(!fs::is_symlink(path,ec)&&fs::is_regular_file(path,ec))fs::remove(path,ec);
        }
        fs::remove(directory,ec); // succeeds only when empty
        fs::remove(directory.parent_path(),ec); // authorized/another generation prevents removal
    }
};
