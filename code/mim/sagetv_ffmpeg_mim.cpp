#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "active_ts_seek.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
static_assert(sizeof(void*) == 8, "SageTV FFmpeg MIM supports Windows x64 only.");
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

static constexpr const char* MIM_VERSION = "0.4.51";

// Windows NVENC is independently qualified; do not accidentally enable the
// still-unqualified Windows QSV reset path when sharing the existing protocol.
static bool runtime_rate_encoder_qualified(const std::string& platform,const std::string& encoder,bool amf_native=false,bool vaapi_native=false) {
    return (platform=="linux-x64"&&(encoder=="h264_qsv"||encoder=="h264_nvenc"||(encoder=="h264_vaapi"&&vaapi_native))) ||
        (platform=="windows-x64"&&(encoder=="h264_nvenc"||(encoder=="h264_amf"&&amf_native)));
}
static bool push_rate_source_qualified(const std::string& platform,bool active) {
    // Windows growing-file ownership is qualified independently of the old
    // completed-file-only Linux mailbox. Raw inputs are still rejected below.
    return !active || platform=="windows-x64";
}

static std::string trim(std::string s) {
    auto is_ws = [](unsigned char c){ return std::isspace(c) != 0; };
    while (!s.empty() && is_ws((unsigned char)s.front())) s.erase(s.begin());
    while (!s.empty() && is_ws((unsigned char)s.back())) s.pop_back();
    return s;
}

static std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return (char)std::tolower(c); });
    return s;
}

static bool ieq(const std::string& a, const std::string& b) { return lower(a) == lower(b); }

// SageTV's Java FormatParser consumes the text emitted by its historical
// FFmpeg fork. Current FFmpeg separates input and stream indexes with a colon
// ("Stream #0:1"), while the stock parser deliberately matches the old dot
// form ("Stream #0.1"). Translate only that delimiter in -dumpmetadata
// output; ordinary FFmpeg/transcode stderr must remain byte-for-byte intact.
static std::string legacy_sagetv_metadata_line(std::string line) {
    size_t search=0;
    while((search=line.find("Stream #",search))!=std::string::npos) {
        size_t p=search+8;
        while(p<line.size() && std::isdigit((unsigned char)line[p])) ++p;
        if(p>=line.size() || line[p]!=':') { search=p; continue; }
        size_t stream=p+1;
        if(stream>=line.size() || !std::isdigit((unsigned char)line[stream])) { search=stream; continue; }
        line[p]='.';
        search=stream;
    }
    return line;
}

static std::string adapt_sagetv_metadata_chunk(std::string& pending,
                                                const char* data, size_t size,
                                                bool finish=false) {
    if(data && size) pending.append(data,size);
    std::string out;
    size_t consumed=0;
    for(;;) {
        size_t nl=pending.find('\n',consumed);
        if(nl==std::string::npos) break;
        out+=legacy_sagetv_metadata_line(pending.substr(consumed,nl-consumed));
        out+='\n';
        consumed=nl+1;
    }
    if(consumed) pending.erase(0,consumed);
    if(finish && !pending.empty()) {
        out+=legacy_sagetv_metadata_line(pending);
        pending.clear();
    }
    return out;
}

static bool parse_bool(const std::string& v, bool def=false) {
    const auto x = lower(trim(v));
    if (x == "1" || x == "true" || x == "yes" || x == "on") return true;
    if (x == "0" || x == "false" || x == "no" || x == "off") return false;
    return def;
}

static long long parse_ll(const std::string& v, long long def=0) {
    try { size_t n=0; long long r=std::stoll(trim(v), &n, 10); return n ? r : def; }
    catch (...) { return def; }
}

static std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    std::stringstream ss(s);
    while (std::getline(ss, cur, ',')) { cur = trim(cur); if (!cur.empty()) out.push_back(cur); }
    return out;
}

class Ini {
public:
    bool load(const fs::path& p) {
        std::ifstream f(p);
        if (!f) return false;
        std::string line, section;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            auto t = trim(line);
            if (t.empty() || t[0] == ';' || t[0] == '#') continue;
            if (t.front() == '[' && t.back() == ']') { section = lower(trim(t.substr(1, t.size()-2))); continue; }
            auto eq = t.find('=');
            if (eq == std::string::npos) continue;
            auto k = lower(trim(t.substr(0, eq)));
            auto v = trim(t.substr(eq+1));
            data_[section][k] = v;
        }
        return true;
    }
    std::string get(const std::string& sec, const std::string& key, const std::string& def="") const {
        auto si=data_.find(lower(sec)); if (si==data_.end()) return def;
        auto ki=si->second.find(lower(key)); return ki==si->second.end()?def:ki->second;
    }
    bool has(const std::string& sec, const std::string& key) const {
        auto si=data_.find(lower(sec));
        return si!=data_.end() && si->second.find(lower(key))!=si->second.end();
    }
    bool get_bool(const std::string& s, const std::string& k, bool d=false) const { return parse_bool(get(s,k,d?"true":"false"), d); }
    // Request-local overrides only. Never writes the authoritative INI.
    void set(const std::string& section,const std::string& key,const std::string& value) { data_[lower(section)][lower(key)]=value; }
    long long get_ll(const std::string& s, const std::string& k, long long d=0) const { return parse_ll(get(s,k,std::to_string(d)), d); }
private:
    std::map<std::string,std::map<std::string,std::string>> data_;
};

class Logger {
public:
    void init(const fs::path& path, bool enabled) {
        enabled_=enabled;
        if (enabled_) { fs::create_directories(path.parent_path().empty()?fs::path("."):path.parent_path()); out_.open(path, std::ios::app); }
    }
    template<typename... T> void log(T&&... xs) {
        if (!enabled_) return;
        std::lock_guard<std::mutex> lk(mu_);
        auto now=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm,&now);
#else
        localtime_r(&now,&tm);
#endif
        out_ << std::put_time(&tm,"%Y-%m-%d %H:%M:%S") << " ";
        (out_ << ... << xs) << '\n'; out_.flush();
    }
private:
    bool enabled_=false; std::ofstream out_; std::mutex mu_;
};

static fs::path executable_path() {
#ifdef _WIN32
    std::vector<wchar_t> buf(32768); DWORD n=GetModuleFileNameW(nullptr,buf.data(),(DWORD)buf.size());
    return n?fs::path(std::wstring(buf.data(),n)):fs::current_path()/"ffmpeg.exe";
#else
    std::vector<char> buf(4096); ssize_t n=readlink("/proc/self/exe",buf.data(),buf.size()-1);
    if (n>0) { buf[(size_t)n]=0; return fs::path(buf.data()); }
    return fs::current_path()/"ffmpeg";
#endif
}

static bool native_file_exists(const fs::path& p) {
#ifdef _WIN32
    // MinGW std::filesystem can report false for an otherwise valid companion
    // executable when SageTV is launched from a WSL UNC path. Ask Win32
    // directly so \\wsl.localhost\... paths work as well as local drive paths.
    const DWORD a = GetFileAttributesW(p.wstring().c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
    std::error_code ec;
    return fs::is_regular_file(p, ec);
#endif
}

static std::string shell_quote(const std::string& s) {
#ifdef _WIN32
    std::string r="\""; for(char c:s){ if(c=='\"') r+="\\\""; else r+=c; } return r+="\"";
#else
    std::string r="'"; for(char c:s){ if(c=='\'') r+="'\\''"; else r+=c; } return r+="'";
#endif
}

#ifdef _WIN32
static std::wstring widen(const std::string& s);
static std::wstring quote_win(const std::wstring& s);
#endif

static std::string display_quote(const std::string& s) {
    if (s.find_first_of(" \t\"'") == std::string::npos) return s;
    std::string r="\""; for(char c:s){ if(c=='\"') r+="\\\""; else r+=c; } return r+="\"";
}

static std::string join_display(const fs::path& exe, const std::vector<std::string>& args) {
    std::ostringstream o; o << display_quote(exe.string()); for (const auto& a:args) o << ' ' << display_quote(a); return o.str();
}

static std::string json_escape(const std::string& value) {
    std::ostringstream out;
    for (unsigned char c : value) {
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b"; break;
            case '\f': out << "\\f"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 0x20) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c) << std::dec;
                else out << static_cast<char>(c);
        }
    }
    return out.str();
}

static long long current_process_id() {
#ifdef _WIN32
    return static_cast<long long>(GetCurrentProcessId());
#else
    return static_cast<long long>(getpid());
#endif
}

static bool process_is_alive(long long pid) {
    if (pid <= 0) return false;
#ifdef _WIN32
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(pid));
    if (!process) return false;
    DWORD code=0; const bool alive=GetExitCodeProcess(process,&code) && code==STILL_ACTIVE;
    CloseHandle(process); return alive;
#else
    return kill(static_cast<pid_t>(pid),0)==0 || errno==EPERM;
#endif
}

// Windows reuses PIDs, including for protected system processes after reboot.
// A live PID alone cannot establish custody of an old running-status record.
static std::optional<uint64_t> status_unsigned(const std::string& record,const std::string& key) {
    const std::string quoted="\""+key+"\"";
    auto at=record.find(quoted);
    if(at==std::string::npos||record.find(quoted,at+quoted.size())!=std::string::npos)return {};
    at+=quoted.size();while(at<record.size()&&std::isspace(static_cast<unsigned char>(record[at])))++at;
    if(at>=record.size()||record[at++]!=':')return {};
    while(at<record.size()&&std::isspace(static_cast<unsigned char>(record[at])))++at;
    const auto begin=at;while(at<record.size()&&std::isdigit(static_cast<unsigned char>(record[at])))++at;
    if(begin==at)return {};
    auto end=at;while(end<record.size()&&std::isspace(static_cast<unsigned char>(record[end])))++end;
    if(end>=record.size()||(record[end]!=','&&record[end]!='}'))return {};
    try{return std::stoull(record.substr(begin,at-begin));}catch(...){return {};}
}

static bool windows_status_identity_matches(long long pid,const std::string& record,uint64_t creation) {
    const auto recorded_pid=status_unsigned(record,"mimPid");
    if(pid<=0||!creation||!recorded_pid||*recorded_pid!=static_cast<uint64_t>(pid))return false;
    const auto exact=status_unsigned(record,"processStartTicks");
    if(record.find("\"processStartTicks\"")!=std::string::npos)return exact&&*exact==creation;
    // Legacy live wrappers remain visible. A process created AFTER their
    // recorded start is a reused PID, not that wrapper. No kill/delete here.
    const auto started=status_unsigned(record,"startedEpochMs");
    constexpr uint64_t epoch_ms=11644473600000ULL;
    return started&&creation/10000ULL>=epoch_ms&&
        creation/10000ULL-epoch_ms<=*started;
}

#ifdef _WIN32
static uint64_t windows_process_start_ticks(long long pid) {
    if(pid<=0||static_cast<uint64_t>(pid)>MAXDWORD)return 0;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(pid));
    if(!process)return 0;
    FILETIME created{},exited{},kernel{},user{};
    const bool ok=GetProcessTimes(process,&created,&exited,&kernel,&user)!=FALSE;
    CloseHandle(process);
    return ok?(static_cast<uint64_t>(created.dwHighDateTime)<<32)|created.dwLowDateTime:0;
}
#endif

static fs::path mim_status_directory(const fs::path& executable_dir, const Ini& ini) {
    fs::path status=trim(ini.get("status","directory","cache/status"));
    if (status.is_relative()) status=executable_dir/status;
    return status;
}

static bool atomic_write_text(const fs::path& destination, const std::string& text) {
    std::error_code ec;
    fs::create_directories(destination.parent_path(),ec);
    const fs::path temporary=destination.string()+".tmp-"+std::to_string(current_process_id());
    {
        std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
        if (!out) return false;
        out << text << '\n';
        if (!out) return false;
    }
#ifdef _WIN32
    // Preserve the prior complete state on sharing failure. Removing it first
    // creates a custody gap (or loses it entirely when a reader holds the file).
    if(!MoveFileExW(temporary.wstring().c_str(),destination.wstring().c_str(),
                   MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temporary,ec);return false;
    }
    return true;
#else
    fs::rename(temporary,destination,ec);
    if (ec) { fs::remove(temporary,ec); return false; }
    return true;
#endif
}

static std::string read_text_file(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    if (!in) return {};
    return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
}

static void print_mim_status(const fs::path& executable_dir, const Ini& ini,
                             const std::string& platform_name) {
    const fs::path directory=mim_status_directory(executable_dir,ini);
    std::vector<std::string> active;
    std::error_code ec;
    if (fs::is_directory(directory,ec)) {
        for (const auto& entry : fs::directory_iterator(directory,ec)) {
            if (ec || !entry.is_regular_file()) continue;
            const std::string name=entry.path().filename().string();
            if (name.rfind("job-",0)!=0 || name.size()<10 || name.substr(name.size()-5)!=".json") continue;
            long long pid=0;
            try { pid=std::stoll(name.substr(4,name.size()-9)); } catch (...) { pid=0; }
            if (!process_is_alive(pid)) { fs::remove(entry.path(),ec); ec.clear(); continue; }
            auto record=trim(read_text_file(entry.path()));
#ifdef _WIN32
            // Preserve unmatched metadata for bounded diagnostic retirement;
            // never delete a concurrently replaced record or touch its PID.
            if(!windows_status_identity_matches(pid,record,windows_process_start_ticks(pid)))continue;
#endif
            if (!record.empty()) active.push_back(record);
        }
    }
    auto last=trim(read_text_file(directory/"last.json"));
    auto last_transcode=trim(read_text_file(directory/"last-transcode.json"));
    std::cout << "{\"mimVersion\":\"" << MIM_VERSION << "\",\"platform\":\""
              << json_escape(platform_name) << "\",\"activeJobs\":[";
    for (size_t i=0;i<active.size();++i) { if (i) std::cout << ','; std::cout << active[i]; }
    std::cout << "],\"lastJob\":" << (last.empty()?"null":last)
              << ",\"lastTranscodeJob\":" << (last_transcode.empty()?"null":last_transcode)
              << "}\n";
}

static bool is_encode_backend(const std::string& backend) {
    return backend=="qsv" || backend=="nvenc" || backend=="vaapi" || backend=="amf" ||
        backend=="d3d12va" || backend=="software";
}

struct CaptionSideChannelSlot {
    int port=0;
    fs::path claim_path;
#ifdef _WIN32
    // A stock Java8 player can terminate MIM without running C++ cleanup.
    // Keep this non-inheritable OS lease for the lifetime of the claim; the
    // kernel removes only our atomically claimed file even on forced stop.
    std::shared_ptr<void> claim_lease;
#endif
    bool claimed() const { return port>0 && !claim_path.empty(); }
};

static bool safe_caption_token(const std::string& token) {
    if(token.size()<24 || token.size()>128) return false;
    return std::all_of(token.begin(),token.end(),[](unsigned char value){
        return std::isalnum(value) || value=='-' || value=='_';
    });
}

// The optional Standard plugin owns and binds a small loopback UDP listener
// pool before advertising slots in the shared MIM status directory. Renaming
// one available slot to a job-specific claim is atomic on both supported host
// filesystems, so simultaneous transcoders cannot interleave their original
// compressed-video streams. If the plugin is absent, disabled, old, or has no
// free listener, no slot exists and the established SageTV command is left
// unchanged.
static CaptionSideChannelSlot claim_caption_side_channel(const Ini& ini,
        const fs::path& status_dir, long long pid, Logger& log) {
    CaptionSideChannelSlot result;
    if(!ini.get_bool("caption_side_channel","enabled",true)) return result;
    fs::path pool=trim(ini.get("caption_side_channel","pool_directory","caption-pool"));
    if(pool.is_relative()) pool=status_dir/pool;
    std::error_code ec;
    if(!fs::is_directory(pool,ec)) return result;
    std::vector<fs::path> candidates;
    for(const auto& entry:fs::directory_iterator(pool,ec)) {
        if(ec) break;
        if(entry.is_regular_file()) candidates.push_back(entry.path());
    }
    std::sort(candidates.begin(),candidates.end());
    for(const auto& available:candidates) {
        const auto name=available.filename().string();
        static const std::string prefix="available-";
        static const std::string suffix=".slot";
        if(name.rfind(prefix,0)!=0 || name.size()<=prefix.size()+suffix.size() ||
                name.substr(name.size()-suffix.size())!=suffix) continue;
        const auto body=name.substr(prefix.size(),name.size()-prefix.size()-suffix.size());
        const auto dash=body.find('-');
        if(dash==std::string::npos) continue;
        const auto port_text=body.substr(0,dash);
        const auto token=body.substr(dash+1);
        const long long port_value=parse_ll(port_text,0);
        if(port_value<1024 || port_value>65535 || !safe_caption_token(token)) continue;
        const fs::path claimed=pool/("job-"+std::to_string(pid)+"-"+port_text+"-"+
                                      token+suffix);
        ec.clear();
        fs::rename(available,claimed,ec);
        if(ec) continue;
#ifdef _WIN32
        HANDLE lease=CreateFileW(claimed.c_str(),GENERIC_READ|DELETE,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if(lease==INVALID_HANDLE_VALUE) {
            const DWORD error=GetLastError();
            // We own only the file just atomically renamed above. Return it
            // to the advertiser if the OS cannot guarantee forced-stop cleanup.
            fs::rename(claimed,available,ec);
            log.log("WARNING caption-side-channel OS lease failed error=",error);
            continue;
        }
        result.claim_lease=std::shared_ptr<void>(lease,[](void* handle){CloseHandle(handle);});
#endif
        result.port=static_cast<int>(port_value);
        result.claim_path=claimed;
        log.log("caption-side-channel: claimed loopback port=",result.port,
                " job=",pid);
        return result;
    }
    return result;
}

static void release_caption_side_channel(const CaptionSideChannelSlot& slot, Logger& log) {
    if(!slot.claimed()) return;
    std::error_code ec;
    fs::remove(slot.claim_path,ec);
    if(ec) log.log("WARNING caption-side-channel claim cleanup failed port=",slot.port,
                   " error=",ec.message());
    else log.log("caption-side-channel: released loopback port=",slot.port);
}

static void append_caption_side_channel_output(std::vector<std::string>& args,
        const Ini& ini, const CaptionSideChannelSlot& slot,
        const std::string& output_preroll="",const std::string& output_limit="") {
    if(!slot.claimed()) return;
    const auto packet_size=std::max<long long>(188,std::min<long long>(65507,
        ini.get_ll("caption_side_channel","udp_packet_size",1316)));
    const auto buffer_size=std::max<long long>(65536,std::min<long long>(16777216,
        ini.get_ll("caption_side_channel","udp_buffer_size",1048576)));
    const auto destination="udp://127.0.0.1:"+std::to_string(slot.port)+
        "?pkt_size="+std::to_string(packet_size)+"&buffer_size="+
        std::to_string(buffer_size)+"&connect=0";
    if(!output_preroll.empty())args.insert(args.end(),{"-ss",output_preroll});
    if(!output_limit.empty())args.insert(args.end(),{"-t",output_limit});
    const std::vector<std::string> output={"-map","0:v:0?","-c:v","copy","-an",
        "-sn","-dn","-f","mpegts",destination};
    args.insert(args.end(),output.begin(),output.end());
}

static std::string mim_status_record(const std::string& platform_name, long long pid,
                                     const std::string& state, const std::string& backend,
                                     const std::string& encoder, bool hardware_decode,
                                     bool active_file, const std::optional<fs::path>& input,
                                     const std::string& output_format, long long started_ms,
                                     std::optional<int> caption_port=std::nullopt,
                                     std::optional<int> exit_code=std::nullopt) {
    const bool hardware_encode=is_encode_backend(backend) && backend!="software";
    std::ostringstream out;
    out << "{\"mimVersion\":\"" << MIM_VERSION << "\",\"platform\":\""
        << json_escape(platform_name) << "\",\"mimPid\":" << pid
        << ",\"state\":\"" << json_escape(state) << "\",\"backend\":\""
        << json_escape(backend) << "\",\"encoder\":\"" << json_escape(encoder)
        << "\",\"hardwareEncode\":" << (hardware_encode?"true":"false")
        << ",\"hardwareDecode\":" << (hardware_decode?"true":"false")
        << ",\"activeFile\":" << (active_file?"true":"false")
        << ",\"input\":\"" << json_escape(input?input->string():"")
        << "\",\"outputFormat\":\"" << json_escape(output_format)
        << "\",\"startedEpochMs\":" << started_ms
#ifdef _WIN32
        << ",\"processStartTicks\":" << windows_process_start_ticks(pid)
#endif
        << ",\"captionSideChannel\":" << (caption_port?"true":"false");
    if (caption_port) out << ",\"captionPort\":" << *caption_port;
    if (exit_code) out << ",\"exitCode\":" << *exit_code;
    out << '}';
    return out.str();
}

static uint64_t fnv1a64(const std::string& s) {
    uint64_t h=1469598103934665603ULL; for(unsigned char c:s){ h^=c; h*=1099511628211ULL; } return h;
}
static std::string hex64(uint64_t v) { std::ostringstream o; o<<std::hex<<std::setw(16)<<std::setfill('0')<<v; return o.str(); }

static std::string file_stamp(const fs::path& p) {
    std::error_code ec; auto size=fs::file_size(p,ec); if(ec) size=0;
    auto t=fs::last_write_time(p,ec); long long tv=0; if(!ec) tv=(long long)t.time_since_epoch().count();
    return std::to_string(size)+":"+std::to_string(tv);
}

static std::string file_identity(const fs::path& p) {
#ifdef _WIN32
    HANDLE h = CreateFileW(p.wstring().c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION info{};
    std::string out;
    if (GetFileInformationByHandle(h, &info)) {
        std::ostringstream o;
        o << std::hex << info.dwVolumeSerialNumber << ":" << info.nFileIndexHigh << ":" << info.nFileIndexLow;
        out = o.str();
    }
    CloseHandle(h);
    return out;
#else
    struct stat st{};
    if (::stat(p.c_str(), &st) != 0) return {};
    return std::to_string((unsigned long long)st.st_dev) + ":" + std::to_string((unsigned long long)st.st_ino);
#endif
}

static bool likely_mpegts(const fs::path& p) {
    auto e = lower(p.extension().string());
    return e == ".ts" || e == ".mts" || e == ".m2ts" || e == ".m2t";
}

static std::pair<int,std::string> run_capture(const fs::path& exe,
                                               const std::vector<std::string>& args,
                                               long long timeout_ms=0) {
#ifdef _WIN32
    // _popen delegates through cmd.exe. Its special first-quoted-token rules
    // misparse an executable under "Program Files", so every capability probe
    // failed even though the same FFmpeg binary ran normally when launched
    // directly. Capture through CreateProcessW instead; this also keeps shell
    // metacharacters in paths and arguments from changing the command.
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    HANDLE read_pipe=nullptr,write_pipe=nullptr;
    if(!CreatePipe(&read_pipe,&write_pipe,&sa,0))
        return {127,"CreatePipe failed error="+std::to_string(GetLastError())};
    if(!SetHandleInformation(read_pipe,HANDLE_FLAG_INHERIT,0)) {
        const DWORD error=GetLastError();
        CloseHandle(read_pipe); CloseHandle(write_pipe);
        return {127,"SetHandleInformation failed error="+std::to_string(error)};
    }

    std::wstring command=quote_win(exe.wstring());
    for(const auto& arg:args) command+=L" "+quote_win(widen(arg));
    std::vector<wchar_t> mutable_command(command.begin(),command.end());
    mutable_command.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput=write_pipe;
    startup.hStdError=write_pipe;
    PROCESS_INFORMATION process{};
    const BOOL started=CreateProcessW(exe.wstring().c_str(),mutable_command.data(),
        nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,exe.parent_path().wstring().c_str(),
        &startup,&process);
    CloseHandle(write_pipe);
    if(!started) {
        const DWORD error=GetLastError();
        CloseHandle(read_pipe);
        return {127,"CreateProcessW failed error="+std::to_string(error)};
    }

    std::string output;
    std::thread reader([&] {
        char buffer[4096];
        DWORD count=0;
        while(ReadFile(read_pipe,buffer,(DWORD)sizeof(buffer),&count,nullptr) && count>0)
            output.append(buffer,(size_t)count);
        CloseHandle(read_pipe);
    });
    const DWORD wait_ms=timeout_ms>0
        ? (DWORD)std::min<long long>(timeout_ms,(long long)MAXDWORD-1)
        : INFINITE;
    const DWORD wait_result=WaitForSingleObject(process.hProcess,wait_ms);
    bool timed_out=wait_result==WAIT_TIMEOUT;
    if(timed_out) {
        TerminateProcess(process.hProcess,124);
        WaitForSingleObject(process.hProcess,INFINITE);
    }
    reader.join();
    DWORD exit_code=1;
    if(!GetExitCodeProcess(process.hProcess,&exit_code)) exit_code=1;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return {timed_out ? 124 : (int)exit_code,output};
#else
    std::string cmd=shell_quote(exe.string()); for(auto& a:args) cmd += " " + shell_quote(a);
    cmd += " 2>&1";
    FILE* fp=popen(cmd.c_str(),"r");
    if(!fp) return {-1,{}};
    std::string out; char b[4096]; while(fgets(b,sizeof(b),fp)) out += b;
    int st=pclose(fp); int rc=WIFEXITED(st)?WEXITSTATUS(st):-1;
    return {rc,out};
#endif
}

static bool has_flag(const std::vector<std::string>& a, const std::string& opt) {
    return std::any_of(a.begin(),a.end(),[&](const std::string& x){return x==opt;});
}
static std::optional<size_t> find_opt(const std::vector<std::string>& a, const std::vector<std::string>& names, size_t start=0) {
    for(size_t i=start;i<a.size();++i) for(auto& n:names) if(a[i]==n) return i; return std::nullopt;
}
static std::optional<std::string> get_opt_value(const std::vector<std::string>& a, const std::vector<std::string>& names) {
    auto i=find_opt(a,names); if(i && *i+1<a.size()) return a[*i+1]; return std::nullopt;
}
static void remove_flag(std::vector<std::string>& a, const std::string& opt) {
    a.erase(std::remove(a.begin(),a.end(),opt),a.end());
}
static void remove_opt_value(std::vector<std::string>& a, const std::vector<std::string>& names) {
    for(size_t i=0;i<a.size();) {
        bool hit=false; for(auto& n:names) if(a[i]==n){hit=true;break;}
        if(hit){ a.erase(a.begin()+i, a.begin()+std::min(a.size(),i+2)); } else ++i;
    }
}
static void remove_input_opt_value(std::vector<std::string>& a, const std::vector<std::string>& names) {
    auto input=find_opt(a,{"-i"});
    size_t end=input.value_or(a.size());
    for(size_t i=0;i<end;) {
        bool hit=false; for(auto& n:names) if(a[i]==n){hit=true;break;}
        if(hit) {
            const auto erase_end=std::min(a.size(),i+2);
            const auto removed=erase_end-i;
            a.erase(a.begin()+i,a.begin()+erase_end);
            end-=std::min(end-i,removed);
        } else ++i;
    }
}
static void remove_output_opt_value(std::vector<std::string>& a, const std::vector<std::string>& names) {
    auto input=find_opt(a,{"-i"});
    size_t i=input ? std::min(a.size(),*input+2) : 0;
    while(i<a.size()) {
        bool hit=false; for(auto& n:names) if(a[i]==n){hit=true;break;}
        if(hit) a.erase(a.begin()+i,a.begin()+std::min(a.size(),i+2)); else ++i;
    }
}
static size_t input_option_pos(const std::vector<std::string>& a) {
    auto i=find_opt(a,{"-i"}); return i?*i:a.size();
}
static size_t after_input_pos(const std::vector<std::string>& a) {
    auto i=find_opt(a,{"-i"}); if(!i) return 0; return std::min(a.size(),*i+2);
}
static void set_input_opt(std::vector<std::string>& a, const std::vector<std::string>& aliases, const std::string& canon, const std::string& value) {
    remove_input_opt_value(a,aliases); auto p=input_option_pos(a); a.insert(a.begin()+p,{canon,value});
}
static void set_output_opt(std::vector<std::string>& a, const std::vector<std::string>& aliases, const std::string& canon, const std::string& value) {
    remove_output_opt_value(a,aliases); auto p=after_input_pos(a); a.insert(a.begin()+p,{canon,value});
}
static void apply_owned_push_startup_rate(std::vector<std::string>& args,long long kbps){
    // A caption-copy output may already follow stdout. Output options must
    // precede the PRIMARY media destination, never the last destination.
    const auto value=std::to_string(kbps*1000);
    set_output_opt(args,{"-b:v","-b"},"-b:v",value);
    set_output_opt(args,{"-maxrate"},"-maxrate",value);
    set_output_opt(args,{"-bufsize"},"-bufsize",value);
}
static std::string owned_push_source_identity(const fs::path& input,bool active){
    if(active||input.string()=="-"||input.string().rfind("pipe:",0)==0)return "";
    std::error_code ec;const auto source=fs::weakly_canonical(input,ec);
    if(ec||!fs::is_regular_file(source,ec)||ec)return "";
    return hex64(fnv1a64(source.string()+":"+file_stamp(source)));
}
static std::string owned_push_rate_source_identity(const fs::path& input,bool active) {
    const auto key=owned_push_source_identity(input,false);
    // A growing snapshot must never inherit completed-file restart memory.
    // Every appended-file stamp produces a new conservative startup identity;
    // this does not change the media clock, seek or the file-follow strategy.
    return active && !key.empty()?hex64(fnv1a64("growing:"+key)):key;
}
// Optional public-plugin audio selection for one stock-owned Push profile.
// Only the primary output's SECOND stock map is audio. Caption/other outputs
// remain byte-for-byte unchanged. Legacy, Direct and DVD callers never enter.
static bool apply_owned_push_audio(const fs::path& status,const std::string& owner,
                                  const fs::path& input,std::vector<std::string>& args) {
    const auto pool=status/"push-control",root=pool/owner;
    const auto authorized=root/"authorized",selection=root/"audio-selection";
    std::error_code ec;
    if(fs::is_symlink(pool,ec)||fs::is_symlink(root,ec)||fs::is_symlink(authorized,ec)||
       !fs::is_regular_file(authorized,ec))return false;
    if(!fs::exists(selection,ec))return true; // no selection: stock defaults
    if(fs::is_symlink(selection,ec)||!fs::is_regular_file(selection,ec)||
       fs::file_size(selection,ec)>8192||ec)return false;
    std::ifstream file(selection);std::string version,source,ordinal,extra;
    if(!std::getline(file,version)||!std::getline(file,source)||!std::getline(file,ordinal)||
       version!="1"||source.empty()||source.size()>4096||source.find('\r')!=std::string::npos||
       ordinal.empty()||ordinal.size()>3||!std::all_of(ordinal.begin(),ordinal.end(),[](unsigned char c){return std::isdigit(c);})||
       (std::getline(file,extra)&&!extra.empty()))return false;
    const auto requested=parse_ll(ordinal,-1);if(requested<0||requested>=128)return false;
    const auto canonical=fs::canonical(input,ec);if(ec||!fs::is_regular_file(canonical,ec)||ec)return false;
    if(canonical.string()!=source)return true; // different source, never inherit
    auto start=after_input_pos(args);size_t end=args.size();
    for(size_t i=start;i<args.size();++i)if(args[i]=="-"||args[i]=="pipe:1"){end=i;break;}
    if(end==args.size())return false;
    std::vector<size_t> maps;
    for(size_t i=start;i+1<end;++i)if(args[i]=="-map"){maps.push_back(i+1);++i;}
    if(maps.empty()){
        args.insert(args.begin()+end,{"-map","0:v:0","-map","0:a:"+std::to_string(requested)});
        return true;
    }
    auto numeric=[](const std::string& value){return value.size()>2&&value.rfind("0:",0)==0&&
        std::all_of(value.begin()+2,value.end(),[](unsigned char c){return std::isdigit(c);});};
    // Our qualified TS rewrite may prepend the optional DVB/Teletext map.
    // It is not the video/audio pair and must survive selected-audio routing.
    if(maps.size()==3&&args[maps.front()]=="0:s?")maps.erase(maps.begin());
    if(maps.size()!=2||!numeric(args[maps[0]])||!numeric(args[maps[1]]))return false;
    args[maps[1]]="0:a:"+std::to_string(requested);
    return true;
}
static std::optional<std::string> get_output_opt_value(const std::vector<std::string>& a,
                                                       const std::vector<std::string>& names) {
    auto input=find_opt(a,{"-i"});
    size_t start=input ? std::min(a.size(),*input+2) : 0;
    auto option=find_opt(a,names,start);
    if(option && *option+1<a.size()) return a[*option+1];
    return std::nullopt;
}
static void add_output_tokens(std::vector<std::string>& a, const std::vector<std::string>& t) {
    auto p=after_input_pos(a); a.insert(a.begin()+p,t.begin(),t.end());
}

static std::string format_seconds(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(3) << value;
    auto text=out.str();
    while(text.size()>1 && text.back()=='0') text.pop_back();
    if(!text.empty() && text.back()=='.') text.pop_back();
    return text;
}

// follow=1 hides AVSEEK_SIZE, so MPEG-TS input -ss can fail silently and emit
// the beginning with a new client clock. Resolve a bounded local byte window
// with the existing probe (without follow), then trim only its short preroll.
// No engine/Core patch, full-file scan, guessed bitrate/byte ratio or new API.
static bool prepare_active_ts_seek(std::vector<std::string>& a,
        const fs::path& ffprobe,const std::optional<fs::path>& input,bool active,
        const std::string& platform_name,Logger& log,std::string& output_preroll) {
    const auto ip=find_opt(a,{"-i"}),sp=find_opt(a,{"-ss"});
    if(!active||!input||!likely_mpegts(*input)||!ip||!sp||*sp>*ip||
       get_opt_value(a,{"-follow"}).value_or("")!="1")return true;
    auto requested=active_ts_seek::number(a[*sp+1]);
    if(!requested||*requested<0)return false;
    if(*requested==0)return true;
    if(get_output_opt_value(a,{"-ss"})||has_flag(a,"-skip_initial_bytes")||
       !native_file_exists(ffprobe))return false;
    if(*requested<3) {
        remove_input_opt_value(a,{"-ss"});
        output_preroll=format_seconds(*requested);
        set_output_opt(a,{"-ss"},"-ss",output_preroll);
        log.log("active-file seek: short bounded output preroll=",output_preroll);
        return true;
    }
    std::error_code ec;const auto size=fs::file_size(*input,ec);
    if(ec||size>static_cast<uintmax_t>(INT64_MAX))return false;
    auto probe=[&](std::vector<std::string> args) {
        if(platform_name=="linux-x64") {
            args.insert(args.begin(),{"--signal=KILL","4s",ffprobe.string()});
            return run_capture("/usr/bin/timeout",args);
        }
        return run_capture(ffprobe,args,4000);
    };
    const auto interval=format_seconds(std::max(0.0,*requested-3))+"%+#240";
    auto first=probe({"-v","error","-select_streams","v:0","-read_intervals",interval,
        "-show_entries","packet=pts_time,pos,flags:format=start_time",
        "-of","compact=p=0:nk=0",input->string()});
    if(first.first!=0)return false;
    const auto plan=active_ts_seek::plan(first.second,*requested,(long long)size);
    if(!plan)return false;
    auto second=probe({"-v","error","-skip_initial_bytes",std::to_string(plan->offset),
        "-show_entries","format=start_time","-of","compact=p=0:nk=0",input->string()});
    if(second.first!=0)return false;
    const auto trim=active_ts_seek::preroll(*plan,*requested,second.second);
    if(!trim)return false;
    remove_input_opt_value(a,{"-ss"});
    set_input_opt(a,{"-skip_initial_bytes"},"-skip_initial_bytes",std::to_string(plan->offset));
    output_preroll=format_seconds(*trim);
    set_output_opt(a,{"-ss"},"-ss",output_preroll);
    log.log("active-file seek: requested=",format_seconds(*requested),
        " byte_offset=",plan->offset," output_preroll=",output_preroll,
        " source_start=",format_seconds(plan->source_start));
    return true;
}

// Stop at the previous video PES while looking for the program table
// before this random-access packet, so the byte seek opens the chosen GOP.
static std::optional<long long> direct_copy_table_offset(const fs::path& input,long long position) {
    constexpr long long packet_size=188;
    if(position<packet_size||position%packet_size!=0)return std::nullopt;
    std::ifstream file(input,std::ios::binary);
    unsigned char packet[packet_size]{};
    auto read_packet=[&](long long offset) {
        file.seekg(offset);
        return bool(file.read(reinterpret_cast<char*>(packet),packet_size))&&packet[0]==0x47;
    };
    if(!read_packet(position)||!(packet[1]&0x40)||!(packet[3]&0x20)||
       packet[4]==0||!(packet[5]&0x40))return std::nullopt;
    const auto video_pid=((packet[1]&0x1f)<<8)|packet[2];
    const auto lower=std::max(0LL,position-packet_size*512);
    for(auto pos=position-packet_size;pos>=lower;pos-=packet_size) {
        if(!read_packet(pos))return std::nullopt;
        const auto pid=((packet[1]&0x1f)<<8)|packet[2];
        if((packet[1]&0x40)&&pid==video_pid)return std::nullopt;
        if((packet[1]&0x40)&&pid==0)return pos;
    }
    return std::nullopt;
}

// Direct Copy cannot make a new keyframe at the requested timestamp. Start
// from the first clean later keyframe and discard audio packets before it.
static void align_direct_copy_seek(std::vector<std::string>& args,
        const std::optional<fs::path>& input,const fs::path& ffprobe,Logger& log) {
    if(!input || !likely_mpegts(*input) || !native_file_exists(*input) ||
       !native_file_exists(ffprobe) || std::count(args.begin(),args.end(),"-i")!=1 ||
       std::count(args.begin(),args.end(),"-f")!=1 ||
       std::count(args.begin(),args.end(),"-ss")!=1 ||
       get_output_opt_value(args,{"-c:v","-vcodec"})!="copy" ||
       get_output_opt_value(args,{"-c:a","-acodec"})!="copy" ||
       find_opt(args,{"-copyts","-start_at_zero","-skip_initial_bytes","-itsoffset","-itsscale",
                      "-seek_timestamp","-sseof","-to","-bsf:a","-absf","-bsf"}))return;
    const auto mux=get_output_opt_value(args,{"-f"});
    if(mux!="mpegts" && (mux!="segment" ||
       get_output_opt_value(args,{"-segment_format"})!="mpegts" ||
       get_output_opt_value(args,{"-segment_list_type"})!="m3u8"))return;

    // Only the Direct profile that maps the first video stream can use v:0's anchor.
    bool map_first_video=false;
    for(auto map=find_opt(args,{"-map"}); map && *map+1<args.size();
        map=find_opt(args,{"-map"},*map+2)) {
        const auto& value=args[*map+1];
        if(value=="0:v:0" || value=="0:v:0?")map_first_video=true;
        else if(value!="0:a?" && value!="0:a:0" && value!="0:a:0?" && value!="0:s?")return;
    }
    if(!map_first_video)return;

    const auto ip=find_opt(args,{"-i"}),seek=find_opt(args,{"-ss"});
    if(!ip || !seek || *seek+1>=*ip)return;
    const auto requested=active_ts_seek::number(args[*seek+1]);
    if(!requested||*requested<=0)return;

    auto probe=[&](std::vector<std::string> options) {
        options.insert(options.begin(),{"--signal=KILL","4s",ffprobe.string(),"-v","error","-select_streams","v:0"});
        options.insert(options.end(),{"-of","compact=p=0:nk=0",input->string()});
        return run_capture("/usr/bin/timeout",options,5000);
    };
    const auto info=probe({"-show_entries","stream=codec_name:format=start_time"});
    const auto origin=active_ts_seek::start_time(info.second);
    if(info.first||!origin||info.second.find("codec_name=h264")==std::string::npos)return;
    const double target=*origin+*requested;
    const auto interval=*requested<2?std::string("%+#240"):format_seconds(target-2)+"%+#240";
    const auto span=probe({"-read_intervals",interval,"-show_entries","packet=pts_time,pos,flags"});
    if(span.first)return;
    std::optional<double> key_pts;
    long long key_pos=0;
    std::istringstream lines(span.second);
    for(std::string line;std::getline(lines,line);) {
        const auto fields=active_ts_seek::fields(line);
        const auto pts=fields.find("pts_time"),pos=fields.find("pos"),flags=fields.find("flags");
        if(pts==fields.end()||pos==fields.end()||flags==fields.end()||
           flags->second.find('K')==std::string::npos)continue;
        const auto time=active_ts_seek::number(pts->second);
        if(!time||*time<target||*time>target+3||(key_pts&&*time>=*key_pts))continue;
        const auto position=parse_ll(pos->second,-1);
        if(position<0)continue;
        key_pts=time;
        key_pos=position;
    }
    if(!key_pts)return;
    const auto offset=direct_copy_table_offset(*input,key_pos);
    if(!offset)return;
    const auto fragment=probe({"-skip_initial_bytes",std::to_string(*offset),"-read_intervals","%+#1",
        "-show_entries","packet=pts_time,flags"});
    if(fragment.first)return;
    const auto first=active_ts_seek::fields(fragment.second.substr(0,fragment.second.find('\n')));
    const auto pts=first.find("pts_time"),flags=first.find("flags");
    if(pts==first.end()||flags==first.end()||flags->second.find('K')==std::string::npos)return;
    const auto verified=active_ts_seek::number(pts->second);
    if(!verified||std::abs(*verified-*key_pts)>.001)return;
    remove_input_opt_value(args,{"-ss"});
    set_input_opt(args,{"-skip_initial_bytes"},"-skip_initial_bytes",std::to_string(*offset));
    // Keep the source clock during demux, then zero it at the verified key.
    // Negative audio PTS is preroll. The zero origin also keeps HLS durations relative.
    set_input_opt(args,{"-itsoffset"},"-itsoffset","-"+pts->second);
    args.insert(args.begin(),"-copyts");
    set_output_opt(args,{"-bsf:a"},"-bsf:a","noise=amount=0:drop='lt(pts,0)'");
    log.log("Direct Copy seek: aligned audio to verified H.264 keyframe at ",pts->second,
            " byte offset=",*offset);
}

static void add_completed_mpegts_seek_preroll(std::vector<std::string>& a,
                                               const Ini& ini,
                                               const std::optional<fs::path>& input,
                                               bool active,
                                               Logger& log) {
    if(active || !input || !likely_mpegts(*input) ||
       !ini.get_bool("seek","completed_mpegts_preroll",false)) return;

    auto input_pos=find_opt(a,{"-i"});
    auto seek_pos=find_opt(a,{"-ss"});
    if(!input_pos || !seek_pos || *seek_pos>*input_pos || *seek_pos+1>=a.size()) return;

    const double preroll=static_cast<double>(std::max<long long>(0,
        ini.get_ll("seek","completed_mpegts_preroll_seconds",5)));
    if(preroll<=0) return;

    double requested=0;
    try {
        size_t consumed=0;
        requested=std::stod(a[*seek_pos+1],&consumed);
        if(consumed!=a[*seek_pos+1].size() || requested<=preroll) return;
    } catch(...) {
        // HH:MM:SS and other FFmpeg time syntaxes remain untouched. SageTV's
        // MiniPlayer path currently emits numeric seconds.
        return;
    }

    const auto input_seek=format_seconds(requested-preroll);
    const auto output_seek=format_seconds(preroll);
    a[*seek_pos+1]=input_seek;
    auto after=after_input_pos(a);
    a.insert(a.begin()+after,{"-ss",output_seek});
    log.log("seek: completed MPEG-TS requested=",format_seconds(requested),
            " input_seek=",input_seek," output_preroll=",output_seek);
}

static std::optional<long long> parse_bitrate_bps(const std::string& s) {
    auto t=lower(trim(s)); if(t.empty()) return std::nullopt; double mult=1;
    if(t.back()=='k'){mult=1000;t.pop_back();} else if(t.back()=='m'){mult=1000000;t.pop_back();} else if(t.back()=='g'){mult=1000000000;t.pop_back();}
    try { return (long long)(std::stod(t)*mult); } catch (...) { return std::nullopt; }
}
static std::string format_bitrate(long long bps) {
    if(bps%1000000==0) return std::to_string(bps/1000000)+"M";
    if(bps%1000==0) return std::to_string(bps/1000)+"k";
    return std::to_string(bps);
}

struct ProbeCache {
    fs::path dir; Logger* log=nullptr;
    fs::path entry(const fs::path& input) const { return dir/(hex64(fnv1a64(fs::absolute(input).lexically_normal().string()))+".cache"); }
    bool hit(const fs::path& input) {
        auto p=entry(input); std::ifstream f(p); if(!f) return false;
        std::string line,path,stamp,identity; bool ok=false;
        while(std::getline(f,line)){
            auto e=line.find('='); if(e==std::string::npos)continue;
            auto k=line.substr(0,e),v=line.substr(e+1);
            if(k=="path")path=v; else if(k=="stamp")stamp=v; else if(k=="identity")identity=v; else if(k=="ok")ok=(v=="1");
        }
        auto abs=fs::absolute(input).lexically_normal().string();
        if(!ok || path!=abs) return false;
        const auto current_id=file_identity(input);
        if(!identity.empty() && !current_id.empty() && identity!=current_id) return false;
        return stamp==file_stamp(input);
    }
    void populate_async(fs::path ffprobe, fs::path input, long long probesize, long long analyze) {
        auto outdir=dir; auto outpath=entry(input); auto* lg=log;
        std::thread([ffprobe,input,probesize,analyze,outdir,outpath,lg](){
            std::error_code ec; fs::create_directories(outdir,ec);
            std::vector<std::string> a={"-v","error","-probesize",std::to_string(probesize),"-analyzeduration",std::to_string(analyze),
                "-show_entries","format=format_name:stream=index,codec_type,codec_name,width,height,avg_frame_rate","-of","compact=p=0:nk=0",input.string()};
            auto [rc,text]=run_capture(ffprobe,a);
            if(rc==0 && text.find("video")!=std::string::npos){
                std::ofstream f(outpath);
                f<<"ok=1\npath="<<fs::absolute(input).lexically_normal().string()<<"\nstamp="<<file_stamp(input)<<"\nidentity="<<file_identity(input)<<"\n";
                f<<"probe="; for(char c:text){ if(c=='\n'||c=='\r') f<<';'; else f<<c; } f<<"\n";
                if(lg) lg->log("probe-cache populated input=",input.string());
            } else if(lg) lg->log("probe-cache miss probe failed rc=",rc," input=",input.string());
        }).detach();
    }
};
struct PlatformInfo { std::string name; };
static PlatformInfo platform_info() {
#ifdef _WIN32
    return {"windows-x64"};
#else
    return {"linux-x64"};
#endif
}

static bool is_management_call(const std::vector<std::string>& a) {
    static const std::set<std::string> direct={"-version","-buildconf","-formats","-demuxers","-muxers","-devices","-codecs","-decoders","-encoders","-bsfs","-protocols","-filters","-pix_fmts","-layouts","-sample_fmts","-dispositions","-colors","-hwaccels"};
    if(a.empty()) return true;
    for(const auto& x:a) {
        if(direct.count(x)) return true;
        if(x=="-h" || x=="-help" || x.rfind("-h=",0)==0) return true;
    }
    return !find_opt(a,{"-i"}).has_value();
}

static fs::path resolve_config_path(const fs::path& exe_dir, const Ini& ini, const PlatformInfo& p, bool probe=false) {
    std::string key;
    if(p.name=="linux-x64") key=probe?"linux_x64_ffprobe":"linux_x64_ffmpeg";
    else key=probe?"windows_x64_ffprobe":"windows_x64_ffmpeg";
    auto raw=ini.get("paths",key, probe?"./ffprobe":"./ffmpeg.real");
    fs::path x(raw);
    if (x.is_relative()) x=exe_dir/x;
#ifdef _WIN32
    // Preserve UNC prefixes exactly. lexically_normal() in older MinGW
    // std::filesystem implementations can mishandle \\server\share paths.
    return x;
#else
    return x.lexically_normal();
#endif
}

static std::string load_capabilities(const fs::path& real, const fs::path& cache_dir, Logger& log) {
    std::error_code ec; fs::create_directories(cache_dir,ec);
    auto key=hex64(fnv1a64(real.string()+":"+file_stamp(real)));
    auto cp=cache_dir/("encoders-"+key+".txt");
    std::ifstream in(cp); if(in){ std::ostringstream ss; ss<<in.rdbuf(); return ss.str(); }
    auto [rc,out]=run_capture(real,{"-hide_banner","-encoders"});
    if(rc==0){ std::ofstream f(cp); f<<out; log.log("capability cache populated for ",real.string()); }
    else log.log("WARNING capability probe failed rc=",rc," for ",real.string());
    return out;
}

// Engine-byte identity, not wrapper revision or an installed GPU, proves that
// the optional native property bridge exists. Cache both yes/no results; an
// old engine never receives an unknown flag or falsely advertises AMF control.
static bool engine_amf_rate_supported(const fs::path& real,const fs::path& cache,Logger& log) {
    std::error_code ec;fs::create_directories(cache,ec);
    const auto path=cache/("amf-rate-"+hex64(fnv1a64(real.string()+":"+file_stamp(real)))+".txt");
    std::ifstream saved(path);std::string value;
    if(saved>>value)return value=="1";
    const auto result=run_capture(real,{"-hide_banner","-h","full"},5000);
    const bool supported=result.first==0&&result.second.find("-sagetvamfratectrl")!=std::string::npos;
    if(result.first==0){std::ofstream out(path);out<<(supported?"1":"0");}
    else log.log("AMF rate capability probe failed rc=",result.first);
    return supported;
}

static bool linux_has_vendor(const std::string& vendor) {
#ifndef _WIN32
    std::error_code ec; fs::path d="/sys/class/drm"; if(!fs::exists(d,ec)) return false;
    for(auto& e:fs::directory_iterator(d,ec)) {
        auto n=e.path().filename().string(); if(n.rfind("renderD",0)!=0) continue;
        std::ifstream f(e.path()/"device/vendor"); std::string v; if(f>>v && lower(v)==lower(vendor)) return true;
    }
#endif
    return false;
}

// WSL exposes GPU-P through a character /dev/dxg, not necessarily the native
// vendor DRM/NVIDIA nodes. Visibility is only permission to run the existing
// real encode preflight, never a positive hardware capability on its own.
static bool wsl2_gpu_bridge_candidate(const std::string& kernel,bool dxg_character) {
    const auto name=lower(kernel);
    return dxg_character&&name.find("microsoft")!=std::string::npos&&name.find("wsl2")!=std::string::npos;
}
static bool linux_auto_gpu_candidate(const std::string& backend,bool intel,bool amd,
                                      bool nvidia,bool wsl_bridge,bool render_character) {
    if(backend=="qsv")return intel;
    if(backend=="nvenc")return nvidia||wsl_bridge;
    if(backend=="vaapi")return intel||amd||(wsl_bridge&&render_character);
    return false;
}
static bool linux_auto_device_present(const std::string& backend) {
#ifndef _WIN32
    std::ifstream file("/proc/sys/kernel/osrelease");std::string kernel;std::getline(file,kernel);
    std::error_code ec;
    const bool wsl=wsl2_gpu_bridge_candidate(kernel,fs::is_character_file("/dev/dxg",ec));
    ec.clear();const bool render=fs::is_character_file("/dev/dri/renderD128",ec);
    return linux_auto_gpu_candidate(backend,linux_has_vendor("0x8086"),linux_has_vendor("0x1002"),
        fs::exists("/dev/nvidiactl")||fs::exists("/dev/nvidia0"),wsl,render);
#else
    return false;
#endif
}

static bool wsl_d3d12_vaapi_host() {
#ifndef _WIN32
    std::ifstream file("/proc/sys/kernel/osrelease");std::string kernel;std::getline(file,kernel);
    std::error_code ec;const char* driver=std::getenv("LIBVA_DRIVER_NAME");
    return driver&&std::string(driver)=="d3d12"&&
        wsl2_gpu_bridge_candidate(kernel,fs::is_character_file("/dev/dxg",ec));
#else
    return false;
#endif
}
// Qualification is deliberately narrower than VAAPI availability. Do not
// advertise untested drivers/cards or change opt-in defaults.
static bool vaapi_rate_profile_qualified(bool wsl,const std::string& driver,bool intel_idr_proof=false) {
    if(wsl&&intel_idr_proof&&
       (driver.find("Mesa Gallium driver 26.2.4 for D3D12 (Intel(R) UHD Graphics 770).")!=std::string::npos ||
        driver.find("Mesa Gallium driver 26.2.4 for D3D12 (Intel(R) Arc(TM) A750 Graphics).")!=std::string::npos))return true;
    if(driver.find("Mesa Gallium driver 26.2.4-")==std::string::npos)return false;
    if(wsl)return driver.find("for D3D12 (AMD Radeon RX 5500)")!=std::string::npos;
    // Native225: actual 6006/2018/5975 kbps, same PID/start and clean decode.
    // Other native cards/drivers/kernels remain fixed/switching fallback.
    return driver.find("for AMD Radeon RX 5500 (radeonsi, navi14,")!=std::string::npos&&
           driver.find("DRM 3.64, 7.0.0-44-generic)")!=std::string::npos;
}
static bool intel_vaapi_rate_patch_identity(const std::string& digest,bool single_list,bool cqp_init,bool idr) {
    // STOCK-019's exact nine-patch release library: ordinary-GOP 6/2/6 Mbps,
    // unchanged PID/start, continuous clocks and full strict decode on both
    // Intel185 adapters. An encoder list or environment flag is not proof.
    return single_list&&cqp_init&&idr&&
        digest=="127a643e020a0f9bcbfd42f868d9d7cd4c3199af44ee497b9ff9bee45164320a";
}
static bool intel_vaapi_opt_in(const char* key) {
    const char* value=std::getenv(key);
    return value&&std::string(value)=="1";
}
static bool intel_vaapi_driver_path_allowed(const fs::path& driver) {
    return driver==fs::path("/opt/vibe-wsl-d3d12/lib64/libgallium-26.2.4.so") ||
           driver==fs::path("/opt/vibe-wsl-d3d12/lib64/libgallium-26.3.2.so");
}
static std::string intel_vaapi_driver_digest() {
#ifndef _WIN32
    static const auto digest=[]() -> std::string {
        const char* paths=std::getenv("LIBVA_DRIVERS_PATH");if(!paths)return "";
        std::error_code ec;
        const auto driver=fs::canonical(fs::path(paths)/"d3d12_drv_video.so",ec);
        if(ec||!intel_vaapi_driver_path_allowed(driver)||!fs::is_regular_file(driver,ec)||ec)return "";
        const auto result=run_capture("/usr/bin/sha256sum",{driver.string()},5000);
        std::istringstream parsed(result.second);std::string digest;parsed>>digest;
        return result.first==0?digest:"";
    }();
    return digest;
#else
    return "";
#endif
}
static bool intel_vaapi_rate_driver_verified() {
    if(!intel_vaapi_opt_in("D3D12_VIDEO_ENCODE_SINGLE_LIST") || !intel_vaapi_opt_in("D3D12_CQP_INITIAL_STATE") ||
       !intel_vaapi_opt_in("D3D12_H264_CBR_CHANGE_AT_IDR"))return false;
    return intel_vaapi_rate_patch_identity(intel_vaapi_driver_digest(),true,true,true);
}
static std::string intel185_open_gop_driver_version(const std::string& digest) {
    if(digest=="14e1b7e60f4255cd0e2e49cb3654e9bf9015f5b5d9e9f48ee7ea6cb223b24b94" ||
       digest=="079c1aad46d833d2011e05bfdc3206a53f01fe89688ff4e617cd2c354d198435")return "26.3.2";
    if(digest=="1c14f27bfd5c4e98ef09772fb8017bf095dbd2d0d007a1e896149b3efacbe303" ||
       digest=="bfb98de64d338bb83cc6e6b0ed4028bd106c599c459207aca0e61080131c0887" ||
       digest=="1549122d12265faabedde9babd81146d23074e6d3e17962d2752d3afacf102b9" ||
       digest=="0dd5c3a3c20b06b5c8430d8f7bd5faf4fc70f6a884e1d3588a9e67106970844b" ||
       digest=="669630a96f72ec8e96b16de2930208bd06589a7b1f0fc027806e911e5f0cfd70" ||
       digest=="188ea4dfd19f5cc90cad9da90230ddbdfbce981dbadd71714bd1a9bc5eec9252" ||
       digest=="cf614c8fc01c3842eb9a1f3cba9802452264016d8f2bec8610d9fa50544d5069")return "26.2.4";
    return "";
}
static bool intel185_open_gop_driver() {
    return wsl_d3d12_vaapi_host()&&!intel185_open_gop_driver_version(intel_vaapi_driver_digest()).empty();
}
static bool intel185_runtime_rate_driver_refused(const std::string& digest) {
    // The first candidate asserted at startup. The RBSP-only correction
    // passed startup/rate but exited139 on an ordinary installed seek.
    // Later fence/cleanup-only candidates also failed ordinary EOF.
    // The codec-lifetime candidate passed Non-Pro but failed a Web seek.
    // The shutdown-drain candidate passed Web and Non-Pro90s but failed
    // ordinary Non-Pro60s startup. None is a qualified runtime-rate profile.
    // Upload-fence capture also failed ordinary startup; later passing runs
    // do not erase that failure or qualify its positive capability cache.
    // Mesa 26.3.2 also crashed in ordinary Non-Pro after the 30-second seek:
    // its exact core reaches Intel's WSL UMD from d3d12_video_encoder_flush.
    // These builds may not inherit a positive cache or standalone qualification.
    return digest=="1c14f27bfd5c4e98ef09772fb8017bf095dbd2d0d007a1e896149b3efacbe303" ||
           digest=="bfb98de64d338bb83cc6e6b0ed4028bd106c599c459207aca0e61080131c0887" ||
           digest=="1549122d12265faabedde9babd81146d23074e6d3e17962d2752d3afacf102b9" ||
           digest=="0dd5c3a3c20b06b5c8430d8f7bd5faf4fc70f6a884e1d3588a9e67106970844b" ||
           digest=="669630a96f72ec8e96b16de2930208bd06589a7b1f0fc027806e911e5f0cfd70" ||
           digest=="188ea4dfd19f5cc90cad9da90230ddbdfbce981dbadd71714bd1a9bc5eec9252" ||
           digest=="cf614c8fc01c3842eb9a1f3cba9802452264016d8f2bec8610d9fa50544d5069" ||
           digest=="079c1aad46d833d2011e05bfdc3206a53f01fe89688ff4e617cd2c354d198435";
}
static bool mesa_d3d12_completed_eof_host() {
    // The guard changes only a completed-file HLS input/output boundary. It
    // does not assert that a particular GPU can decode or encode the source:
    // those stages retain their real encoder/stream preflight and fallback.
    // Match the WSL D3D12 VAAPI environment, never a server address, adapter
    // name or one trial driver's digest. Legacy INI key stays as an opt-out.
    return wsl_d3d12_vaapi_host();
}

// Exact completed source only. The container duration includes the final
// presentation interval; subtract one source frame before bounding both
// outputs. The explicit loop keeps the WSL VAAPI encoder away from the
// driver EOF transition, while -t prevents any replay entering the playlist.
static std::optional<std::string> completed_eof_output_limit(
        const fs::path& ffprobe,const fs::path& source,
        const std::vector<std::string>& args,Logger& log,double safety_seconds=0.0) {
    if(!native_file_exists(ffprobe)||!native_file_exists(source)||
       std::count(args.begin(),args.end(),"-i")!=1||
       find_opt(args,{"-stream_loop","-t","-to","-sseof"}))return std::nullopt;
    double seek=0;
    if(auto value=get_opt_value(args,{"-ss"})) {
        auto parsed=active_ts_seek::number(*value);
        if(!parsed||*parsed<0)return std::nullopt;
        seek=*parsed;
    }
    const auto before=file_stamp(source);
    auto probe=run_capture(ffprobe,{"-v","error","-select_streams","v:0",
        "-show_entries","format=duration:stream=avg_frame_rate",
        "-of","default=noprint_wrappers=1",source.string()},5000);
    if(probe.first!=0||before!=file_stamp(source))return std::nullopt;
    std::optional<double> duration,frame_rate;
    std::istringstream lines(probe.second);
    for(std::string line;std::getline(lines,line);) {
        const auto equal=line.find('=');if(equal==std::string::npos)continue;
        const auto key=trim(line.substr(0,equal)),value=trim(line.substr(equal+1));
        if(key=="duration")duration=active_ts_seek::number(value);
        else if(key=="avg_frame_rate") {
            const auto slash=value.find('/');
            auto numerator=active_ts_seek::number(value.substr(0,slash));
            auto denominator=slash==std::string::npos?std::optional<double>(1):
                active_ts_seek::number(value.substr(slash+1));
            if(numerator&&denominator&&*denominator>0)frame_rate=*numerator / *denominator;
        }
    }
    if(!duration||!frame_rate||*duration<=0||*duration>14*86400||
       *frame_rate<20||*frame_rate>120)return std::nullopt;
    const auto remaining=*duration-seek-1.0 / *frame_rate-safety_seconds;
    if(remaining<0.5)return std::nullopt;
    const auto limit=format_seconds(remaining);
    log.log("compat: completed Intel WSL EOF loop bounded source=",source.string(),
            " seek=",format_seconds(seek)," output_seconds=",limit);
    return limit;
}
static bool apply_intel185_software_rate_profile(std::vector<std::string>& args,bool qualified_host) {
    if(!qualified_host || get_output_opt_value(args,{"-c:v","-vcodec","-codec:v"}).value_or("")!="h264_vaapi" ||
       has_flag(args,"-hwaccel") || get_output_opt_value(args,{"-bf"}).value_or("0")!="0")return false;
    const auto sei=get_output_opt_value(args,{"-sei"});
    const auto workers=get_opt_value(args,{"-filter_threads"});
    // Match the qualified software-frame rate profile after exact driver,
    // engine and opt-in checks. This does not repair the old Mesa reader;
    // that driver remains refused before its cached capability is considered.
    if((sei && *sei!="-a53_cc") || (workers && *workers!="1"))return false;
    if(!sei)set_output_opt(args,{"-sei"},"-sei","-a53_cc");
    if(!workers)args.insert(args.begin(),{"-filter_threads","1"});
    return true;
}
static bool intel185_completed_gpu_rate_profile(const Ini& ini,
        const std::vector<std::string>& args,bool active,bool completed_eof_requested) {
    // An external same-PID high/low/recovery probe passed with MPEG-2 VAAPI
    // decode, VPP, A/53 captions and H.264 VAAPI encode on this exact Mesa
    // build. The Web client's hardware-decode profile may download frames for
    // a selected software filter, so an omitted hwaccel_output_format is not
    // software decoding. Broaden only its completed-file/EOF-bounded profile;
    // retain ordinary playback and other hardware/driver restrictions.
    return !active && completed_eof_requested &&
        intel_vaapi_driver_digest()=="14e1b7e60f4255cd0e2e49cb3654e9bf9015f5b5d9e9f48ee7ea6cb223b24b94" &&
        ini.get_bool("stdinctrl","intel185_completed_eof_loop",true) &&
        get_opt_value(args,{"-hwaccel"})=="vaapi" &&
        (!get_opt_value(args,{"-hwaccel_output_format"}) ||
         get_opt_value(args,{"-hwaccel_output_format"})=="vaapi") &&
        get_output_opt_value(args,{"-c:v","-vcodec","-codec:v"})=="h264_vaapi";
}
static fs::path vaapi_rate_ini_file(const fs::path& real) {
    const char* custom=std::getenv("SAGETV_FFMPEG_MIM_INI");
    return custom&&*custom?fs::path(custom):real.parent_path()/"ffmpeg.real.ini";
}
static std::string vaapi_rate_device(const fs::path& real) {
    if(wsl_d3d12_vaapi_host())return "/dev/dri/card0";
    Ini ini;if(!ini.load(vaapi_rate_ini_file(real)))return "";
    const auto device=trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
    const std::string prefix="/dev/dri/renderD";
    if(device.compare(0,prefix.size(),prefix)!=0)return "";
    const auto suffix=device.substr(prefix.size());
    if(suffix.size()!=3||suffix.find_first_not_of("0123456789")!=std::string::npos)return "";
    const auto number=std::stoi(suffix);if(number<128||number>255)return "";
    std::error_code ec;
    return fs::is_character_file(device,ec)&&!ec?device:"";
}
static fs::path vaapi_rate_cache_file(const fs::path& real) {
    std::string identity="measured-rate-proof-v7:"+real.string()+":"+file_stamp(real);
    // The synthetic settings test copies the INI to an owned scratch and
    // changes logging/output policy. Rate support belongs to the physical
    // encoder, not those unrelated settings. The selected render device and
    // driver/environment identities below still invalidate hardware changes.
    // WSL recreates /dev nodes and their inode/mtime on restart. Use their
    // stable character-device numbers, not those ephemeral filesystem fields.
    // A new host-driver package changes the installed driver-directory names;
    // a Mesa change alters its content digest below. Neither is a time TTL.
    // Runtime output failures still invalidate the proof immediately.
    for(const char* key:{"LIBVA_DRIVER_NAME","LIBVA_DRIVERS_PATH","MESA_D3D12_DEFAULT_ADAPTER_NAME",
            "D3D12_MPEG2_EXPERIMENTAL","D3D12_VIDEO_ENCODE_SINGLE_LIST",
            "D3D12_CQP_INITIAL_STATE","D3D12_H264_CBR_CHANGE_AT_IDR"}){
        const char* value=std::getenv(key);identity+=":"+std::string(key)+"="+(value?value:"");
    }
    if(wsl_d3d12_vaapi_host())identity+=":"+intel_vaapi_driver_digest();
    const auto device_number=[](const fs::path& p)->std::string {
#ifndef _WIN32
        struct stat st{};if(::stat(p.c_str(),&st)!=0||!S_ISCHR(st.st_mode))return "missing";
        return std::to_string((unsigned long long)st.st_rdev);
#else
        return file_identity(p);
#endif
    };
    for(const auto& file:{fs::path("/dev/dxg"),fs::path("/dev/dri/card0")})
        identity+=":"+file.string()+":"+device_number(file);
    if(wsl_d3d12_vaapi_host()) {
        std::vector<std::string> host_drivers;std::error_code ec;
        for(fs::directory_iterator it("/usr/lib/wsl/drivers",ec),end;!ec&&it!=end;it.increment(ec))
            host_drivers.push_back(it->path().filename().string());
        std::sort(host_drivers.begin(),host_drivers.end());
        for(const auto& name:host_drivers)identity+=":host-driver="+name;
    }
    const auto selected_device=vaapi_rate_device(real);
    if(!selected_device.empty()) {
        const auto pci=fs::path("/sys/class/drm")/fs::path(selected_device).filename()/"device";
        identity+=":"+selected_device+":"+device_number(selected_device)+":"+
            read_text_file(pci/"vendor")+":"+read_text_file(pci/"device")+":"+
            read_text_file(pci/"subsystem_vendor")+":"+read_text_file(pci/"subsystem_device");
    }
    for(const auto& driver:{"/usr/lib/x86_64-linux-gnu/dri/radeonsi_drv_video.so",
            "/usr/lib/x86_64-linux-gnu/dri/iHD_drv_video.so",
            "/usr/lib/x86_64-linux-gnu/dri/d3d12_drv_video.so"})
        identity+=":"+std::string(driver)+":"+file_stamp(driver);
    const char* libraries=std::getenv("LIBVA_DRIVERS_PATH");
    if(libraries&&*libraries)identity+=":"+file_stamp(fs::path(libraries)/"d3d12_drv_video.so");
    return real.parent_path()/"cache/capabilities"/("vaapi-rate-"+hex64(fnv1a64(identity))+".ok");
}
static bool vaapi_rate_cached(const fs::path& path) {
    std::error_code ec;
    if(fs::is_symlink(path.parent_path(),ec)||fs::is_symlink(path,ec)||
       !fs::is_regular_file(path,ec)||fs::file_size(path,ec)>8||ec)return false;
    return read_text_file(path)=="1\n";
}
static bool intel185_open_gop_rate_verified(const fs::path& real,const std::string& driver) {
    const std::string version=intel185_open_gop_driver_version(intel_vaapi_driver_digest());
    const bool arc=driver.find("Mesa Gallium driver "+version+" for D3D12 (Intel(R) Arc(TM) A750 Graphics).")!=std::string::npos;
    const bool uhd=driver.find("Mesa Gallium driver "+version+" for D3D12 (Intel(R) UHD Graphics 770).")!=std::string::npos;
    if((!arc&&!uhd) || !intel185_open_gop_driver() ||
       !intel_vaapi_opt_in("D3D12_VIDEO_ENCODE_SINGLE_LIST") ||
       !intel_vaapi_opt_in("D3D12_H264_CBR_CHANGE_AT_IDR") ||
       intel_vaapi_opt_in("D3D12_CQP_INITIAL_STATE")!=uhd)return false;
    Ini ini;if(!ini.load(vaapi_rate_ini_file(real)) ||
        !ini.get_bool("stdinctrl",uhd?"intel185_uhd_open_gop_rate":"intel185_arc_open_gop_rate",false))return false;
    const auto engine=run_capture("/usr/bin/sha256sum",{real.string()},8000);
    std::istringstream parsed(engine.second);std::string digest;parsed>>digest;
    return engine.first==0&&digest=="0e7015a6a975cc85906b129773d2220b4a791ceb8072b838f1344d3db516f077";
}
static bool engine_vaapi_rate_supported(const fs::path& real,Logger& log) {
    const bool wsl=wsl_d3d12_vaapi_host();
    // STOCK-020: the staged Open-GOP driver failed ordinary installed startup
    // before producing video. Refuse its runtime capability before consulting
    // any standalone/pre-install positive cache. Fixed/switching playback and
    // the previously qualified driver profiles remain independently available.
    if(wsl && intel185_runtime_rate_driver_refused(intel_vaapi_driver_digest()))return false;
    const auto selected_device=vaapi_rate_device(real);
    if(selected_device.empty())return false;
    const auto proof=vaapi_rate_cache_file(real);
    if(vaapi_rate_cached(proof))return true;
    const auto help=run_capture(real,{"-hide_banner","-h","encoder=h264_vaapi"},5000);
    if(help.first||help.second.find("sagetv_runtime_rate")==std::string::npos)return false;
    // Read the live driver identity on a cache miss. Never expire a healthy
    // proof merely by elapsed time while watching; exact identities invalidate
    // it after engine/selected-device/driver changes. Failed runtime
    // output also removes this owned proof below, without replaying media.
    const auto device=run_capture(real,{"-hide_banner","-loglevel","verbose",
        "-init_hw_device","vaapi=rateprobe:"+selected_device,"-f","lavfi","-i",
        "color=black:size=320x180:rate=1","-frames:v","1","-f","null","-"},5000);
    // Preserve previously measured, exact-profile qualifications. An unknown
    // card/driver must instead pass the explicit packet-measured test below.
    const bool prior=device.first==0&&
        (vaapi_rate_profile_qualified(wsl,device.second)||
         (wsl&&vaapi_rate_profile_qualified(true,device.second,true)&&intel_vaapi_rate_driver_verified())||
         intel185_open_gop_rate_verified(real,device.second));
    if(prior){
        std::error_code ec;
        if(!fs::is_symlink(proof.parent_path(),ec)){
            fs::create_directories(proof.parent_path(),ec);
            if(!ec)atomic_write_text(proof,"1");
        }
    }
    return prior;
}
// Administrator-invoked qualification, never run in a playback or capability
// query. The native option is enabled only in this owned synthetic encode.
// Positive proof is tied to the exact engine, selected device and driver.
static int qualify_vaapi_rate(const fs::path& real,const fs::path& ffprobe,Logger& log) {
#ifdef _WIN32
    (void)real;(void)ffprobe;(void)log;
    std::cout<<"{\"state\":\"UNAVAILABLE\",\"reason\":\"linux_vaapi_only\"}\n";
    return 78;
#else
    const auto device=vaapi_rate_device(real);
    const auto proof=vaapi_rate_cache_file(real);
    const auto help=run_capture(real,{"-hide_banner","-h","encoder=h264_vaapi"},5000);
    if(device.empty()||help.first||help.second.find("sagetv_runtime_rate")==std::string::npos){
        std::cout<<"{\"state\":\"UNAVAILABLE\",\"reason\":\"device_or_engine\"}\n";return 78;
    }
    std::string pattern=(fs::temp_directory_path()/"vibe-vaapi-rate-XXXXXX").string();
    std::vector<char> writable(pattern.begin(),pattern.end());writable.push_back('\0');
    char* created=::mkdtemp(writable.data());
    if(!created){std::cout<<"{\"state\":\"FAIL\",\"reason\":\"scratch\"}\n";return 1;}
    const fs::path scratch(created), output=scratch/"rate.ts";
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{scratch};
    std::vector<std::string> argv={real.string(),"-hide_banner","-loglevel","info","-sagetvratectrl",
        "-init_hw_device","vaapi=rateprobe:"+device,"-filter_hw_device","rateprobe",
        "-re","-f","lavfi","-i","testsrc2=size=1280x720:rate=60","-t","60","-an",
        "-vf","format=nv12,hwupload=extra_hw_frames=32","-c:v","h264_vaapi",
        "-sagetv_runtime_rate","1","-b:v","6000k","-maxrate","6000k","-bufsize","6000k",
        "-bf","0","-g","120","-nostats","-f","mpegts","-y",output.string()};
    std::string command="{ sleep 20; printf 'videorateadapt -4000\\n'; sleep 20; printf 'videorateadapt +4000\\n'; } |";
    for(const auto& arg:argv)command+=" "+shell_quote(arg);
    const auto encode=run_capture("/usr/bin/timeout",{"--kill-after=5s","85s","/bin/sh","-c",command},90000);
    if(encode.first!=0||encode.second.find("SageTV VAAPI rate submitted target=2000000")==std::string::npos||
       encode.second.find("SageTV VAAPI rate submitted target=6000000")==std::string::npos){
        log.log("VAAPI runtime-rate qualification failed encode rc=",encode.first);
        std::cout<<"{\"state\":\"FAIL\",\"reason\":\"encode_or_control\"}\n";return 1;
    }
    const auto packets=run_capture(ffprobe,{"-v","error","-select_streams","v:0","-show_packets",
        "-show_entries","packet=pts_time,dts_time,size","-of","csv=p=0",output.string()},30000);
    if(packets.first!=0){std::cout<<"{\"state\":\"FAIL\",\"reason\":\"packet_probe\"}\n";return 1;}
    double bytes[3]={0,0,0},first=0,last_pts=0,last_dts=0;int counts[3]={0,0,0};
    bool have=false,continuous=true;int total=0;
    std::istringstream lines(packets.second);std::string line;
    while(std::getline(lines,line)){
        std::istringstream fields(line);std::string pts_text,dts_text,size_text;
        if(!std::getline(fields,pts_text,',')||!std::getline(fields,dts_text,',')||
           !std::getline(fields,size_text,','))continue;
        try{
            const double pts=std::stod(pts_text),dts=std::stod(dts_text),size=std::stod(size_text);
            if(!std::isfinite(pts)||!std::isfinite(dts)||size<0){continuous=false;break;}
            if(!have){first=pts;have=true;}
            else if(pts<=last_pts||pts-last_pts>.05||dts<=last_dts||dts-last_dts>.05){continuous=false;break;}
            last_pts=pts;last_dts=dts;++total;
            const double elapsed=pts-first;
            for(int i=0;i<3;i++)if(elapsed>=8+i*20&&elapsed<18+i*20){bytes[i]+=size;++counts[i];}
        }catch(const std::exception&){continuous=false;break;}
    }
    const double high=bytes[0]*.0008,low=bytes[1]*.0008,recovered=bytes[2]*.0008;
    const auto decode=run_capture(real,{"-hide_banner","-v","error","-xerror","-nostdin","-i",output.string(),
        "-map","0:v:0","-f","null","-"},30000);
    const bool pass=continuous&&total>=3500&&counts[0]>=550&&counts[1]>=550&&counts[2]>=550&&
        high>4500&&high<7500&&low>1400&&low<2600&&recovered>4500&&recovered<7500&&
        low<high*.5&&recovered>low*2&&decode.first==0&&decode.second.empty();
    if(pass){
        std::error_code ec;
        if(fs::is_symlink(proof.parent_path(),ec)||fs::is_symlink(proof,ec)){
            std::cout<<"{\"state\":\"FAIL\",\"reason\":\"proof_path\"}\n";return 1;
        }
        fs::create_directories(proof.parent_path(),ec);
        if(ec||!atomic_write_text(proof,"1")){
            std::cout<<"{\"state\":\"FAIL\",\"reason\":\"proof_write\"}\n";return 1;
        }
    }
    std::cout<<"{\"state\":\""<<(pass?"PASS":"FAIL")<<"\",\"sameProcess\":true,\"packetCount\":"<<total
             <<",\"clockContinuous\":"<<(continuous?"true":"false")<<",\"decode\":"<<((decode.first==0&&decode.second.empty())?"true":"false")
             <<",\"measuredKbps\":["<<high<<","<<low<<","<<recovered<<"]}\n";
    return pass?0:1;
#endif
}
static bool native_rate_capability(const std::string& platform,const std::string& codec,
        const fs::path& real,const fs::path& cache,Logger& log) {
    return runtime_rate_encoder_qualified(platform,codec,
        platform=="windows-x64"&&codec=="h264_amf"&&engine_amf_rate_supported(real,cache,log),
        platform=="linux-x64"&&codec=="h264_vaapi"&&engine_vaapi_rate_supported(real,log));
}
static bool apply_wsl_vaapi_reference_guard(std::vector<std::string>& args,bool qualified_host) {
    if(!qualified_host||get_output_opt_value(args,{"-c:v","-vcodec","-codec:v"}).value_or("")!="h264_vaapi"||
       get_output_opt_value(args,{"-bf"}).value_or("0")!="0"||get_output_opt_value(args,{"-refs"}))return false;
    // This Mesa/D3D12 path emits invalid H.264 references with the implicit
    // encoder default. Only the independently decoded zero-B/one-reference
    // profile is qualified. Never alter explicit refs/B-frames or native Linux.
    set_output_opt(args,{"-refs"},"-refs","1");return true;
}

static bool apply_intel_wsl_vaapi_filter_guard(std::vector<std::string>& args,bool qualified_host) {
    if(!qualified_host || get_output_opt_value(args,{"-c:v","-vcodec","-codec:v"}).value_or("")!="h264_vaapi" ||
       get_opt_value(args,{"-hwaccel"}).value_or("")!="vaapi" ||
       get_opt_value(args,{"-hwaccel_output_format"}).value_or("")!="vaapi" ||
       get_opt_value(args,{"-filter_threads"}))return false;
    // STOCK-020: implicit CPU filter-worker pools expose an Intel WSL
    // decoder submission crash near EOF. Both exact cards complete6/6
    // production-shape tail runs with one filter worker, including strict
    // segment decode; the unmodified control still crashes. GPU decoding,
    // VPP/encoding, captions, geometry and cadence are unchanged. Do not
    // change explicit caller policy, native Linux/Windows or another vendor.
    args.insert(args.begin(),{"-filter_threads","1"});return true;
}

static bool wsl_vaapi_software_resize(std::string& filter,bool qualified_default) {
    if(!qualified_default)return false;
    // WSL D3D12 VPP can crash even with valid encode surfaces. Software decode
    // must not silently introduce a GPU scaler just because -s was requested.
    // Match only built-in templates: preserve explicit/custom filter policy.
    const std::string gpu="format=nv12,hwupload,scale_vaapi=w=%w%:h=%h%";
    const std::string cpu="scale=w=%w%:h=%h%,format=nv12,hwupload";
    const std::string deint="yadif=deint=interlaced,";
    if(filter==gpu){filter=cpu;return true;}
    if(filter==deint+gpu){filter=deint+cpu;return true;}
    return false;
}

static std::string hardware_probe_identity(const Ini& ini,const fs::path& real,
                                           const std::string& backend,
                                           const std::string& encoder) {
    std::string identity=real.string()+":"+file_stamp(real)+":"+backend+":"+encoder;
#ifndef _WIN32
    identity+=":"+trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
    if(backend=="vaapi"&&wsl_d3d12_vaapi_host()) {
        // A preflight from one WSL GPU must not certify another selected GPU.
        // Include the selection and driver identity, never a card-model allowlist.
        const char* adapter=std::getenv("MESA_D3D12_DEFAULT_ADAPTER_NAME");
        const char* drivers=std::getenv("LIBVA_DRIVERS_PATH");
        identity+=":wsl-adapter="+std::string(adapter?adapter:"");
        identity+=":boot="+read_text_file("/proc/sys/kernel/random/boot_id");
        identity+=":dxg="+file_identity("/dev/dxg");
        identity+=":wsl-drivers="+file_stamp("/usr/lib/wsl/drivers");
        if(drivers&&*drivers)
            identity+=":mesa="+file_stamp(fs::path(drivers)/"d3d12_drv_video.so");
    }
#endif
    return hex64(fnv1a64(identity));
}

static fs::path hardware_preflight_path(const Ini& ini,const fs::path& real,
                                       const fs::path& cache_dir,
                                       const std::string& backend,
                                       const std::string& encoder) {
    return cache_dir/("preflight-"+hardware_probe_identity(ini,real,backend,encoder)+".ok");
}

static std::string wsl_d3d12_adapter_name(const std::string& diagnostic) {
    const auto driver=diagnostic.find("VAAPI driver: Mesa Gallium driver ");
    if(driver==std::string::npos)return "";
    const auto marker=diagnostic.find(" for D3D12 (",driver);
    if(marker==std::string::npos)return "";
    const auto driver_line_end=diagnostic.find_first_of("\r\n",driver);
    if(driver_line_end!=std::string::npos&&marker>driver_line_end)return "";
    const auto start=marker+std::string(" for D3D12 (").size();
    const auto line_end=diagnostic.find_first_of("\r\n",start);
    // The adapter may itself contain parentheses, e.g. Intel(R).
    const auto terminator=diagnostic.find(").",start);
    if(terminator==std::string::npos || (line_end!=std::string::npos&&terminator>line_end))return "";
    return trim(diagnostic.substr(start,terminator-start));
}

static bool wsl_vaapi_adapter_matches(const fs::path& real,const std::string& device,Logger& log) {
    if(!wsl_d3d12_vaapi_host())return true;
    const char* configured=std::getenv("MESA_D3D12_DEFAULT_ADAPTER_NAME");
    if(!configured||!*configured)return true;
    const auto probe=run_capture(real,{"-hide_banner","-loglevel","verbose","-init_hw_device",
        "vaapi=adapterprobe:"+device,"-f","lavfi","-i","color=black:size=320x180:rate=1",
        "-frames:v","1","-f","null","-"},5000);
    const auto actual=probe.first==0?wsl_d3d12_adapter_name(probe.second):"";
    if(actual.empty()||lower(actual).find(lower(trim(configured)))==std::string::npos) {
        log.log("WARNING WSL VAAPI adapter selection mismatch requested=",configured,
                " actual=",actual.empty()?"unknown":actual);
        return false;
    }
    log.log("WSL VAAPI adapter selected actual=",actual);
    return true;
}

static bool wsl_vaapi_amd_adapter(const fs::path& real,const std::string& device) {
    if(!wsl_d3d12_vaapi_host()||device.empty())return false;
    std::string actual;
    if(const char* configured=std::getenv("MESA_D3D12_DEFAULT_ADAPTER_NAME");configured&&*configured)
        actual=configured;
    else {
        const auto probe=run_capture(real,{"-hide_banner","-loglevel","verbose","-init_hw_device",
            "vaapi=adapterprobe:"+device,"-f","lavfi","-i","color=black:size=320x180:rate=1",
            "-frames:v","1","-f","null","-"},5000);
        if(probe.first==0)actual=wsl_d3d12_adapter_name(probe.second);
    }
    actual=lower(actual);
    return actual.find("radeon")!=std::string::npos||actual.find("amd")!=std::string::npos;
}

static std::string hardware_preflight_input(const std::string& backend,bool wsl_d3d12=false,
                                           bool native_windows=false) {
    // NVENC on a working RTX 2060 rejects 64x64 as below its minimum frame
    // dimensions. Native RX5500 VAAPI also requires width/height >=128;
    // WSL D3D12 requires width >=160. Probe availability with valid geometry,
    // not an artificial format rejection. This changes no media geometry,
    // decode/filter selection, rate qualification or other encoder probes.
    // Native RX5500 AMF and D3D12 also reject 64x64; identical probes at
    // 320x180 succeed. This is availability geometry, not decode/filter or
    // runtime-rate qualification. Preserve all other platform probes.
    (void)wsl_d3d12; // Retain existing helper call contract.
    return backend=="nvenc"||backend=="vaapi"||
           (native_windows&&(backend=="amf"||backend=="d3d12va")) ? "color=black:size=320x180:rate=1"
                            : "color=black:size=64x64:rate=1";
}

static bool hardware_encode_preflight(const Ini& ini, const fs::path& real,
                                      const fs::path& cache_dir, Logger& log,
                                      const std::string& backend,
                                      const std::string& encoder) {
#ifdef _WIN32
    if(!ini.get_bool("hardware","preflight_hardware_encode",true) || backend=="software")
        return true;
    std::error_code ec;
    fs::create_directories(cache_dir,ec);
    const auto cache_file=hardware_preflight_path(ini,real,cache_dir,backend,encoder);
    if(native_file_exists(cache_file)) {
        log.log("hardware preflight cache HIT backend=",backend," encoder=",encoder);
        return true;
    }

    const long long timeout_ms=std::max<long long>(1000,
        ini.get_ll("hardware","preflight_timeout_ms",5000));
    std::vector<std::string> args={"-hide_banner","-loglevel","error"};
    if(backend=="d3d12va") {
        args.insert(args.end(),{"-init_hw_device","d3d12va=hw","-filter_hw_device","hw"});
    }
    args.insert(args.end(),{"-f","lavfi","-i",hardware_preflight_input(backend,false,true),
                            "-frames:v","1","-an"});
    if(backend=="d3d12va")
        args.insert(args.end(),{"-vf","format=nv12,hwupload"});
    args.insert(args.end(),{"-c:v",encoder,"-f","null","-"});

    auto [rc,output]=run_capture(real,args,timeout_ms);
    if(rc!=0) {
        if(output.size()>1000) output.resize(1000);
        for(char& c:output) if(c=='\r' || c=='\n') c=' ';
        log.log("WARNING hardware preflight failed backend=",backend,
                " encoder=",encoder," rc=",rc," diagnostic=",output);
        return false;
    }
    const auto temporary=cache_file.string()+".tmp."+
        std::to_string((unsigned long long)GetCurrentProcessId());
    {
        std::ofstream saved(temporary,std::ios::trunc);
        saved << "backend=" << backend << "\nencoder=" << encoder << "\n";
    }
    fs::rename(temporary,cache_file,ec);
    if(ec) {
        fs::remove(cache_file,ec);
        ec.clear();
        fs::rename(temporary,cache_file,ec);
    }
    if(ec) fs::remove(temporary,ec);
    log.log("hardware preflight PASS backend=",backend," encoder=",encoder);
    return true;
#else
    auto dev=trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
    if(backend=="vaapi"&&!wsl_vaapi_adapter_matches(real,dev,log))return false;
    if(!ini.get_bool("hardware","preflight_hardware_encode",true) || backend=="software")
        return true;
    const fs::path timeout_exe="/usr/bin/timeout";
    if(!native_file_exists(timeout_exe)) {
        log.log("WARNING hardware preflight skipped because /usr/bin/timeout is unavailable");
        return true;
    }

    std::error_code ec;
    fs::create_directories(cache_dir,ec);
    const auto cache_file=hardware_preflight_path(ini,real,cache_dir,backend,encoder);
    if(native_file_exists(cache_file)) {
        log.log("hardware preflight cache HIT backend=",backend," encoder=",encoder);
        return true;
    }

    long long timeout_ms=std::max<long long>(1000,
        ini.get_ll("hardware","preflight_timeout_ms",5000));
    long long timeout_seconds=std::max<long long>(1,(timeout_ms+999)/1000);
    std::vector<std::string> args={"--signal=KILL",std::to_string(timeout_seconds)+"s",
        real.string(),"-hide_banner","-loglevel","error"};
    if(backend=="qsv") {
        args.insert(args.end(),{"-init_hw_device","qsv:hw,child_device="+dev});
    } else if(backend=="vaapi") {
        args.insert(args.end(),{"-vaapi_device",dev});
    }
    args.insert(args.end(),{"-f","lavfi","-i",hardware_preflight_input(backend,wsl_d3d12_vaapi_host()),
                            "-frames:v","1","-an"});
    if(backend=="vaapi")
        args.insert(args.end(),{"-vf","format=nv12,hwupload"});
    args.insert(args.end(),{"-c:v",encoder,"-f","null","-"});

    auto [rc,output]=run_capture(timeout_exe,args);
    if(rc!=0) {
        if(output.size()>1000) output.resize(1000);
        for(char& c:output) if(c=='\r' || c=='\n') c=' ';
        log.log("WARNING hardware preflight failed backend=",backend,
                " encoder=",encoder," rc=",rc," diagnostic=",output);
        return false;
    }

    const auto temporary=cache_file.string()+".tmp."+std::to_string((long long)getpid());
    {
        std::ofstream saved(temporary,std::ios::trunc);
        saved << "backend=" << backend << "\nencoder=" << encoder << "\n";
    }
    fs::rename(temporary,cache_file,ec);
    if(ec) {
        fs::remove(cache_file,ec);
        ec.clear();
        fs::rename(temporary,cache_file,ec);
    }
    if(ec) fs::remove(temporary,ec);
    log.log("hardware preflight PASS backend=",backend," encoder=",encoder);
    return true;
#endif
}

static fs::path runtime_quarantine_path(const Ini& ini,const fs::path& real,
                                        const fs::path& cache_dir,
                                        const std::string& backend,
                                        const std::string& encoder) {
    const auto key=hardware_probe_identity(ini,real,backend,encoder);
    return cache_dir/("runtime-failure-"+key+".bad");
}

static bool runtime_backend_quarantined(const Ini& ini, const fs::path& real,
                                        const fs::path& cache_dir, Logger& log,
                                        const std::string& backend,
                                        const std::string& encoder) {
    if(backend=="software" || !ini.get_bool("hardware","runtime_failure_quarantine",true))
        return false;
    const auto marker=runtime_quarantine_path(ini,real,cache_dir,backend,encoder);
    std::ifstream in(marker);
    long long failed_ms=0;
    if(!(in>>failed_ms) || failed_ms<=0) return false;
    const auto now_ms=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto ttl_ms=std::max<long long>(0,
        ini.get_ll("hardware","runtime_failure_quarantine_seconds",3600))*1000;
    if(ttl_ms>0 && now_ms-failed_ms<ttl_ms) {
        log.log("hardware runtime quarantine HIT backend=",backend,
                " encoder=",encoder," remaining_ms=",ttl_ms-(now_ms-failed_ms));
        return true;
    }
    std::error_code ec;
    fs::remove(marker,ec);
    if(!ec) log.log("hardware runtime quarantine expired backend=",backend,
                    " encoder=",encoder);
    return false;
}

static void quarantine_runtime_backend(const Ini& ini, const fs::path& real,
                                       const fs::path& cache_dir, Logger& log,
                                       const std::string& backend,
                                       const std::string& encoder,
                                       int rc) {
    if(backend=="software" || !is_encode_backend(backend)) return;
    std::error_code ec;
    // A proven device failure disproves this positive probe even when the user
    // disables negative quarantine. Do not invalidate healthy ages/rate-only
    // changes or another encoder/device, and never retry exposed media here.
    const bool removed=fs::remove(hardware_preflight_path(ini,real,cache_dir,backend,encoder),ec);
    if(backend=="vaapi"&&encoder=="h264_vaapi"){
        const auto proof=vaapi_rate_cache_file(real);std::error_code rate_error;
        if(!fs::is_symlink(proof,rate_error))fs::remove(proof,rate_error);
    }
    if(ec)log.log("WARNING failed to invalidate hardware preflight backend=",backend,
                  " encoder=",encoder," error=",ec.message());
    else if(removed)log.log("hardware preflight invalidated after device failure backend=",
                           backend," encoder=",encoder);
    if(!ini.get_bool("hardware","runtime_failure_quarantine",true))return;
    ec.clear();
    fs::create_directories(cache_dir,ec);
    const auto marker=runtime_quarantine_path(ini,real,cache_dir,backend,encoder);
    const auto now_ms=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto temporary=marker.string()+".tmp."+std::to_string(current_process_id());
    {
        std::ofstream out(temporary,std::ios::trunc);
        out << now_ms << "\nbackend=" << backend << "\nencoder=" << encoder
            << "\nrc=" << rc << "\n";
    }
    fs::rename(temporary,marker,ec);
    if(ec) {
        fs::remove(marker,ec);
        ec.clear();
        fs::rename(temporary,marker,ec);
    }
    if(ec) fs::remove(temporary,ec);
    log.log("WARNING quarantined failed hardware backend=",backend,
            " encoder=",encoder," rc=",rc);
}

static std::string choose_backend(const Ini& ini, const PlatformInfo& p, const fs::path& real,
                                  const fs::path& cache, Logger& log, const std::string& family,
                                  bool hardware_allowed=true) {
    const auto policy=ini.get("session","encoder_policy","server");
    const auto pinned=ini.get("session","hardware_backend","auto");
    auto configured=policy=="software"?std::string("software"):
        policy=="hardware_only"||policy=="prefer_hardware"?std::string("auto"):
        lower(ini.get("hardware","backend","auto"));
    auto caps=load_capabilities(real,cache,log);
    auto has=[&](const std::string& e){return !e.empty() && caps.find(e)!=std::string::npos;};
    auto enc=[&](const std::string& b){
        if(family=="hevc") {
            if(b=="software") return std::string("libx265");
            if(b=="d3d12va") return std::string("hevc_d3d12va");
            return std::string("hevc_")+b;
        }
        if(b=="software") return std::string("libx264");
        if(b=="d3d12va") return std::string("h264_d3d12va");
        return std::string("h264_")+b;
    };

    // A configured backend can also occur in the preference list. Keep the
    // bounded runtime result for this selection pass so an unavailable device
    // cannot impose the preflight timeout twice before software fallback.
    std::map<std::string,bool> preflight_results;
    auto preflight=[&](const std::string& b){
        const auto key=b+":"+enc(b);
        const auto found=preflight_results.find(key);
        if(found!=preflight_results.end()) return found->second;
        const bool usable=hardware_encode_preflight(ini,real,cache,log,b,enc(b));
        preflight_results.emplace(key,usable);
        return usable;
    };

    auto backend_usable=[&](const std::string& b){
        if(policy=="hardware_only"&&b=="software")return false;
        if(policy=="software"&&b!="software")return false;
        if(!hardware_allowed && b!="software") return false;
        if(!has(enc(b))) return false;
        if(runtime_backend_quarantined(ini,real,cache,log,b,enc(b))) return false;
#ifndef _WIN32
        if((b=="qsv"||b=="nvenc"||b=="vaapi")&&!linux_auto_device_present(b)) return false;
        if(b=="amf" || b=="d3d12va") return false;
#else
        if(b=="vaapi") return false;
#endif
        return b=="software" || preflight(b);
    };

    if(pinned!="auto") {
        // An owned request is stricter than the site's preference: never
        // silently select a different accelerator or software for this session.
        // The shipped targets are Linux/Windows, not macOS.
        if(pinned=="videotoolbox")return "unavailable";
#ifndef _WIN32
        if(pinned=="amf"||pinned=="d3d12va")return "unavailable";
#else
        if(pinned=="vaapi")return "unavailable";
#endif
        if(policy!="software" && hardware_allowed && has(enc(pinned)) &&
           !runtime_backend_quarantined(ini,real,cache,log,pinned,enc(pinned)) &&
           preflight(pinned))return pinned;
        log.log("WARNING requested hardware backend unavailable: ",pinned);
        return "unavailable";
    }
    if(configured!="auto") {
        // An explicitly configured backend is authoritative. Require the encoder to be
        // compiled in and, on Linux, pass the bounded runtime preflight. The
        // preflight itself is authoritative for container device visibility;
        // a simple host-path check is not used for explicit configurations.
        if((hardware_allowed || configured=="software") && has(enc(configured)) &&
           !runtime_backend_quarantined(ini,real,cache,log,configured,enc(configured)) &&
           (configured=="software" || preflight(configured))) return configured;
        log.log("WARNING configured backend=",configured," does not expose ",enc(configured),"; falling back");
    }

    auto preference=ini.get("hardware",p.name=="linux-x64"?"linux_preference":"windows_preference",
                                 p.name=="linux-x64"?"qsv,nvenc,vaapi,software":"qsv,nvenc,amf,d3d12va,software");
    // Prefer/Only must not inherit a software-first server preference.
    if(policy=="hardware_only"||policy=="prefer_hardware")
        preference=p.name=="linux-x64"?"qsv,nvenc,vaapi,software":"qsv,nvenc,amf,d3d12va,software";
    auto prefs=split_csv(preference);
    for(auto b:prefs){ b=lower(b); if(backend_usable(b)) return b; }

    // If no hardware encoder exists, preserve SageTV's request through a software encoder
    // rather than silently turning a requested transcode into stream copy.
    if(backend_usable("software")) return "software";
    return "unavailable";
}

static std::string first_line(std::string text) {
    const auto newline=text.find_first_of("\r\n");
    if(newline!=std::string::npos) text.resize(newline);
    return trim(text);
}

// Report one authoritative capability snapshot for the Standard plugin and
// STVi. Keep detection here beside backend selection so the UI cannot drift
// into claiming hardware is usable when MIM will actually choose software.
static void print_mim_capabilities(const fs::path& executable_dir, const Ini& ini,
                                   const PlatformInfo& platform, const fs::path& real,
                                   Logger& log) {
    const fs::path cache=executable_dir/"cache"/"capabilities";
    const bool real_present=native_file_exists(real);
    const auto caps=real_present ? load_capabilities(real,cache,log) : std::string();
    auto encoder=[](const std::string& backend) {
        if(backend=="software") return std::string("libx264");
        if(backend=="d3d12va") return std::string("h264_d3d12va");
        return std::string("h264_")+backend;
    };
    auto compiled=[&](const std::string& backend) {
        const auto name=encoder(backend);
        return !name.empty() && caps.find(name)!=std::string::npos;
    };
    auto device_present=[&](const std::string& backend) {
        if(backend=="software") return true;
#ifdef _WIN32
        // Windows has no bounded device enumerator yet. Encoder presence is
        // the same conservative proxy used by the existing Windows selector;
        // preflight remains explicitly null below rather than claiming it ran.
        if(backend=="vaapi") return false;
        return compiled(backend);
#else
        if(backend=="qsv"||backend=="nvenc"||backend=="vaapi") return linux_auto_device_present(backend);
        return false;
#endif
    };

    struct State {
        std::string name;
        std::string encoder;
        bool compiled=false;
        bool device=false;
        // -1 means the platform has no bounded preflight implementation.
        int preflight=-1;
        bool usable=false;
    };
    std::vector<State> states;
    for(const auto& name: {std::string("vaapi"),std::string("qsv"),std::string("nvenc"),
                           std::string("amf"),std::string("d3d12va"),std::string("software")}) {
        State state;
        state.name=name;
        state.encoder=encoder(name);
        state.compiled=real_present && compiled(name);
        state.device=real_present && device_present(name);
        if(name=="software") state.preflight=state.compiled ? 1 : 0;
        else state.preflight=(state.compiled && state.device &&
            hardware_encode_preflight(ini,real,cache,log,name,state.encoder)) ? 1 : 0;
        state.usable=state.compiled && state.device &&
            (name=="software" || state.preflight==1 || state.preflight==-1);
        if(platform.name=="windows-x64" && name=="vaapi") state.usable=false;
        if(platform.name=="linux-x64" && (name=="amf" || name=="d3d12va")) state.usable=false;
        states.push_back(state);
    }

    std::string ffmpeg_version;
    if(real_present) {
        const auto version=run_capture(real,{"-version"});
        if(version.first==0) ffmpeg_version=first_line(version.second);
    }
    const auto selected=real_present
        ? choose_backend(ini,platform,real,cache,log,"h264",true)
        : std::string("unavailable");

    std::cout << "{\"mimVersion\":\"" << json_escape(MIM_VERSION)
              << "\",\"platform\":\"" << json_escape(platform.name)
              << "\",\"ffmpegVersion\":\"" << json_escape(ffmpeg_version)
              << "\",\"selectedBackend\":\"" << json_escape(selected)
              << "\",\"dvdStreamTransform\":true,\"dvdVideoDemux\":true,\"ownedDirectStreams\":true,\"responsiveHlsRevision\":1,\"runtimeBitrateControlRevision\":1,\"runtimeBitrateNvencRevision\":"<<((platform.name=="linux-x64"||platform.name=="windows-x64")?1:0)
              <<",\"runtimeBitrateWindowsRevision\":"<<(platform.name=="windows-x64"?1:0)
              <<",\"runtimeBitrateAmfRevision\":"<<((platform.name=="windows-x64"&&real_present&&engine_amf_rate_supported(real,cache,log))?1:0)
              <<",\"runtimeBitrateVaapiRevision\":"<<((platform.name=="linux-x64"&&real_present&&engine_vaapi_rate_supported(real,log))?1:0)
              <<",\"completedEofLoopRevision\":"<<(mesa_d3d12_completed_eof_host()?1:0)
              <<",\"pushWindowsRevision\":"<<(platform.name=="windows-x64"?1:0)
              <<",\"pushRuntimeRevision\":1,\"pushStartupRevision\":"<<((platform.name=="linux-x64"||platform.name=="windows-x64")?1:0)<<",\"pushFastStopRevision\":"<<((platform.name=="linux-x64"||platform.name=="windows-x64")?1:0)<<",\"pushAudioSelectionRevision\":"<<((platform.name=="linux-x64"||platform.name=="windows-x64")?1:0)<<",\"pushCaptionWaitRevision\":1,\"encoderPolicyRevision\":1,\"hardwareBackendRevision\":1,\"backends\":{";
    for(size_t index=0;index<states.size();++index) {
        const auto& state=states[index];
        if(index) std::cout << ',';
        std::cout << "\"" << state.name << "\":{\"encoder\":\"" << json_escape(state.encoder)
                  << "\",\"compiled\":" << (state.compiled?"true":"false")
                  << ",\"devicePresent\":" << (state.device?"true":"false")
                  << ",\"preflight\":";
        if(state.preflight<0) std::cout << "null";
        else std::cout << (state.preflight?"true":"false");
        std::cout << ",\"usable\":" << (state.usable?"true":"false") << "}";
    }
    std::cout << "}}\n";
}

struct HardwareTestStage {
    std::string state="unsupported";
    std::string diagnostic;
};

struct HardwareTestBackend {
    std::string name;
    HardwareTestStage decode,filter,encode,pipeline,caption_side_channel,fallback_pipeline;
};

static std::string hardware_test_diagnostic(std::string output,
        const fs::path& temporary_dir, const fs::path& executable_dir);
static std::pair<int,std::string> run_hardware_test_command(const fs::path& real,
        const std::vector<std::string>& ffmpeg_args, long long timeout_ms);

static size_t count_binary_pattern(const fs::path& path,
                                   const std::vector<unsigned char>& pattern) {
    if(pattern.empty()) return 0;
    std::ifstream input(path,std::ios::binary);
    if(!input) return 0;
    std::vector<unsigned char> data;
    char byte=0;
    while(input.get(byte)) data.push_back(static_cast<unsigned char>(byte));
    size_t count=0;
    for(size_t at=0;at+pattern.size()<=data.size();++at) {
        if(std::equal(pattern.begin(),pattern.end(),data.begin()+at)) ++count;
    }
    return count;
}

// Build an actual MPEG-2 fixture carrying A/53 user data. This follows the
// same MPEG-2 picture-user-data layout used by broadcast streams and avoids a
// false-positive test that merely asks FFmpeg whether an encoder advertises
// -a53cc. The original compressed video can consequently be stream-copied by
// a second output while the first output uses a fully hardware-resident
// decode/filter/encode pipeline.
static HardwareTestStage create_captioned_hardware_fixture(const fs::path& real,
        const fs::path& temporary_dir, const fs::path& executable_dir,
        long long timeout_ms, fs::path& fixture) {
    const fs::path elementary=temporary_dir/"mpeg2-source.m2v";
    const fs::path captioned=temporary_dir/"mpeg2-captioned.m2v";
    const auto source=run_hardware_test_command(real,
        {"-hide_banner","-loglevel","error","-f","lavfi","-i",
         "testsrc2=size=640x360:rate=25","-t","2","-an","-pix_fmt","yuv420p",
         "-c:v","mpeg2video","-g","12","-bf","0","-f","mpeg2video","-y",
         elementary.string()},timeout_ms);
    if(source.first!=0 || !native_file_exists(elementary)) {
        return {"fail","elementary fixture: exit="+std::to_string(source.first)+" "+
            hardware_test_diagnostic(source.second,temporary_dir,executable_dir)};
    }

    std::ifstream input(elementary,std::ios::binary);
    std::vector<unsigned char> bytes;
    char byte=0;
    while(input.get(byte)) bytes.push_back(static_cast<unsigned char>(byte));
    static const std::vector<unsigned char> a53={
        0x00,0x00,0x01,0xb2,0x47,0x41,0x39,0x34,0x03,0x44,0xff,0xfc,
        0x94,0x2e,0xfc,0x94,0x20,0xfc,0x48,0x49,0xfc,0x94,0x2f,0xff};
    std::ofstream output(captioned,std::ios::binary|std::ios::trunc);
    bool picture=false;
    size_t injected=0;
    for(size_t at=0;at<bytes.size();++at) {
        if(at+3<bytes.size() && bytes[at]==0 && bytes[at+1]==0 &&
                bytes[at+2]==1) {
            const unsigned int code=bytes[at+3];
            if(code==0) picture=true;
            else if(code>=1 && code<=0xaf && picture) {
                output.write(reinterpret_cast<const char*>(a53.data()),
                             static_cast<std::streamsize>(a53.size()));
                picture=false;
                ++injected;
            }
        }
        output.put(static_cast<char>(bytes[at]));
    }
    output.close();
    if(!output || injected<25) {
        return {"fail","only "+std::to_string(injected)+" A/53 picture records were injected"};
    }

    fixture=temporary_dir/"mpeg2-captioned-source.ts";
    const auto mux=run_hardware_test_command(real,
        {"-hide_banner","-loglevel","error","-fflags","+genpts","-r","25",
         "-i",captioned.string(),"-map","0:v:0","-c:v","copy","-an","-sn","-dn",
         "-f","mpegts","-y",fixture.string()},timeout_ms);
    if(mux.first!=0 || !native_file_exists(fixture)) {
        return {"fail","caption fixture mux: exit="+std::to_string(mux.first)+" "+
            hardware_test_diagnostic(mux.second,temporary_dir,executable_dir)};
    }
    const auto preserved=count_binary_pattern(fixture,{0x47,0x41,0x39,0x34});
    if(preserved<25) return {"fail","caption fixture retained only "+
        std::to_string(preserved)+" GA94 records"};
    return {"pass",std::to_string(preserved)+" timed GA94 records"};
}

static std::string hardware_test_diagnostic(std::string output, const fs::path& temporary_dir,
                                            const fs::path& executable_dir) {
    const auto replace_all=[](std::string& value,const std::string& from,const std::string& to) {
        if(from.empty()) return;
        size_t at=0;
        while((at=value.find(from,at))!=std::string::npos) {
            value.replace(at,from.size(),to); at+=to.size();
        }
    };
    replace_all(output,temporary_dir.string(),"<synthetic-test>");
    replace_all(output,executable_dir.string(),"<runtime>");
    for(char& c:output) if(c=='\r' || c=='\n' || c=='\t') c=' ';
    while(output.find("  ")!=std::string::npos) replace_all(output,"  "," ");
    output=trim(output);
    if(output.size()>1200) output=output.substr(output.size()-1200);
    return output;
}

static std::pair<int,std::string> run_hardware_test_command(const fs::path& real,
        const std::vector<std::string>& ffmpeg_args, long long timeout_ms) {
#ifdef _WIN32
    return run_capture(real,ffmpeg_args,timeout_ms);
#else
    const fs::path timeout_exe="/usr/bin/timeout";
    if(!native_file_exists(timeout_exe)) return {125,"/usr/bin/timeout is unavailable"};
    std::vector<std::string> args={"--signal=KILL",
        std::to_string(std::max<long long>(1,(timeout_ms+999)/1000))+"s",real.string()};
    args.insert(args.end(),ffmpeg_args.begin(),ffmpeg_args.end());
    return run_capture(timeout_exe,args);
#endif
}

static HardwareTestStage run_hardware_test_stage(const fs::path& real,
        const std::vector<std::string>& args, const fs::path& temporary_dir,
        const fs::path& executable_dir, long long timeout_ms) {
    const auto result=run_hardware_test_command(real,args,timeout_ms);
    HardwareTestStage stage;
    stage.state=result.first==0 ? "pass" : "fail";
    stage.diagnostic=result.first==0 ? "" :
        ("exit="+std::to_string(result.first)+" "+
         hardware_test_diagnostic(result.second,temporary_dir,executable_dir));
    return stage;
}

static std::vector<std::string> hardware_decode_prefix(const std::string& backend,
        const Ini& ini, const PlatformInfo& platform) {
    const auto device=trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
    if(backend=="qsv") {
        std::vector<std::string> result;
        if(platform.name=="linux-x64") result={"-init_hw_device","qsv=hw,child_device="+device,"-filter_hw_device","hw"};
        result.insert(result.end(),{"-hwaccel","qsv","-hwaccel_device","hw","-hwaccel_output_format","qsv"});
        return result;
    }
    if(backend=="vaapi") return {"-vaapi_device",device,"-hwaccel","vaapi","-hwaccel_device",device,"-hwaccel_output_format","vaapi"};
    if(backend=="nvenc") return {"-hwaccel","cuda","-hwaccel_output_format","cuda"};
    if(backend=="amf") return {"-hwaccel","d3d11va","-hwaccel_output_format","d3d11"};
    if(backend=="d3d12va") return {"-hwaccel","d3d12va","-hwaccel_output_format","d3d12"};
    return {};
}

static void append_args(std::vector<std::string>& destination,
                        std::initializer_list<std::string> values) {
    destination.insert(destination.end(),values.begin(),values.end());
}

// Explicit, bounded synthetic test used by the Standard plugin. It never reads
// user media, changes ffmpeg.real.ini, or changes backend selection. The MPEG-2
// input and H.264 output mirror SageTV Fixed/DVD transcoding and deliberately
// prove decode, filtering, encoding, and their combined path separately.
static int print_mim_hardware_test(const fs::path& executable_dir, const Ini& ini,
        const PlatformInfo& platform, const fs::path& real, Logger& log) {
    if(!native_file_exists(real)) {
        std::cout << "{\"schemaVersion\":1,\"state\":\"error\",\"summary\":\"FFmpeg runtime is missing\",\"backends\":{}}\n";
        return 0;
    }
    const auto started=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const fs::path temp=executable_dir/"cache"/("hardware-test-"+
        std::to_string(current_process_id())+"-"+std::to_string(started));
    std::error_code ec;
    fs::create_directories(temp,ec);
    struct Cleanup { fs::path path; ~Cleanup(){ std::error_code ignored; fs::remove_all(path,ignored); } } cleanup{temp};
    if(ec) {
        std::cout << "{\"schemaVersion\":1,\"state\":\"error\",\"summary\":\"Unable to create synthetic-test directory\",\"backends\":{}}\n";
        return 0;
    }
    const long long stage_timeout=std::max<long long>(3000,
        ini.get_ll("hardware","diagnostic_timeout_ms",12000));
    fs::path fixture;
    const auto fixture_result=create_captioned_hardware_fixture(real,temp,executable_dir,
                                                                 stage_timeout,fixture);
    if(fixture_result.state!="pass") {
        std::cout << "{\"schemaVersion\":1,\"state\":\"error\",\"summary\":\"Captioned synthetic MPEG-2 fixture failed\",\"diagnostic\":\""
                  << json_escape(fixture_result.diagnostic) << "\",\"backends\":{}}\n";
        return 0;
    }

    const auto encoders=load_capabilities(real,executable_dir/"cache"/"capabilities",log);
    auto has_encoder=[&](const std::string& encoder){ return encoders.find(encoder)!=std::string::npos; };
    std::vector<HardwareTestBackend> results;
    for(const auto& backend: {std::string("vaapi"),std::string("qsv"),std::string("nvenc"),
                              std::string("amf"),std::string("d3d12va"),std::string("software")}) {
        HardwareTestBackend test; test.name=backend;
        const bool platform_supported = backend=="software" ||
            (platform.name=="windows-x64" ? backend!="vaapi" : (backend!="amf" && backend!="d3d12va"));
        const std::string encoder=backend=="software" ? "libx264" :
            (backend=="d3d12va" ? "h264_d3d12va" : "h264_"+backend);
        if(!platform_supported) {
            test.decode.diagnostic=test.filter.diagnostic=test.encode.diagnostic=test.pipeline.diagnostic=
                test.caption_side_channel.diagnostic=test.fallback_pipeline.diagnostic=
                "not available on "+platform.name;
            results.push_back(test); continue;
        }
        if(!has_encoder(encoder)) {
            test.decode.diagnostic=test.filter.diagnostic=test.encode.diagnostic=test.pipeline.diagnostic=
                test.caption_side_channel.diagnostic=test.fallback_pipeline.diagnostic=
                encoder+" is not compiled";
            results.push_back(test); continue;
        }

        if(backend=="software") {
            test.decode=run_hardware_test_stage(real,{"-hide_banner","-loglevel","error","-i",fixture.string(),"-frames:v","12","-an","-f","null","-"},temp,executable_dir,stage_timeout);
            test.filter=run_hardware_test_stage(real,{"-hide_banner","-loglevel","error","-i",fixture.string(),"-frames:v","12","-an","-vf","scale=320:180,format=yuv420p","-f","null","-"},temp,executable_dir,stage_timeout);
            test.encode=run_hardware_test_stage(real,{"-hide_banner","-loglevel","error","-f","lavfi","-i","color=black:size=320x180:rate=25","-frames:v","12","-an","-c:v",encoder,"-f","null","-"},temp,executable_dir,stage_timeout);
            test.pipeline=run_hardware_test_stage(real,{"-hide_banner","-loglevel","error","-i",fixture.string(),"-frames:v","12","-an","-vf","scale=320:180,format=yuv420p","-c:v",encoder,"-f","null","-"},temp,executable_dir,stage_timeout);
            const fs::path caption_copy=temp/(backend+"-caption-copy.ts");
            const auto combined=run_hardware_test_stage(real,
                {"-hide_banner","-loglevel","error","-i",fixture.string(),
                 "-map","0:v:0","-frames:v","12","-an","-vf","scale=320:180,format=yuv420p",
                 "-c:v",encoder,"-f","null","-",
                 "-map","0:v:0","-frames:v","12","-an","-sn","-dn","-c:v","copy",
                 "-f","mpegts","-y",caption_copy.string()},temp,executable_dir,stage_timeout);
            const auto records=count_binary_pattern(caption_copy,{0x47,0x41,0x39,0x34});
            test.caption_side_channel=combined;
            if(combined.state=="pass" && records>=8)
                test.caption_side_channel.diagnostic=std::to_string(records)+" original-video GA94 records";
            else if(combined.state=="pass") {
                test.caption_side_channel.state="fail";
                test.caption_side_channel.diagnostic="original-video output retained only "+
                    std::to_string(records)+" GA94 records";
            }
            test.fallback_pipeline.state="pass";
            test.fallback_pipeline.diagnostic="same as the software pipeline";
            results.push_back(test); continue;
        }

        auto prefix=hardware_decode_prefix(backend,ini,platform);
        std::vector<std::string> base={"-hide_banner","-loglevel","error"};
        base.insert(base.end(),prefix.begin(),prefix.end());
        append_args(base,{"-i",fixture.string(),"-frames:v","12","-an"});
        auto decode=base;
        append_args(decode,{"-vf","hwdownload,format=nv12","-f","null","-"});
        test.decode=run_hardware_test_stage(real,decode,temp,executable_dir,stage_timeout);

        std::string hardware_filter;
        if(backend=="qsv") hardware_filter="scale_qsv=w=320:h=180";
        else if(backend=="vaapi") hardware_filter="scale_vaapi=w=320:h=180";
        else if(backend=="nvenc") hardware_filter="scale_cuda=w=320:h=180";
        else if(backend=="amf") {
            hardware_filter="scale_d3d11=width=320:height=180:format=nv12";
            const auto help=run_capture(real,{"-hide_banner","-h","filter=scale_d3d11"},5000);
            if(platform.name=="windows-x64"&&help.first==0&&help.second.find("render_target_only")!=std::string::npos)
                hardware_filter+=":render_target_only=1";
        }
        if(hardware_filter.empty()) {
            test.filter.diagnostic="no matching hardware scaler is available";
            test.pipeline.diagnostic="full hardware path requires a matching hardware scaler";
        } else {
            auto filter=base;
            append_args(filter,{"-vf",hardware_filter+",hwdownload,format=nv12","-f","null","-"});
            test.filter=run_hardware_test_stage(real,filter,temp,executable_dir,stage_timeout);
            auto pipeline=base;
            append_args(pipeline,{"-vf",hardware_filter,"-c:v",encoder});
            // WSL D3D12 VA-API can assert when the diagnostic leaves H.264
            // rate control implicit. Production transcodes specify a bitrate;
            // make this short synthetic test exercise the same encoder mode.
            if(backend=="vaapi" && wsl_d3d12_vaapi_host())
                append_args(pipeline,{"-b:v","2500k"});
            append_args(pipeline,{"-f","null","-"});
            test.pipeline=run_hardware_test_stage(real,pipeline,temp,executable_dir,stage_timeout);

            // Prove a single FFmpeg job can keep the primary path fully on the
            // selected GPU while independently copying the untouched source
            // video for caption extraction. The secondary output never enters
            // SageTV's stdout transport and therefore cannot add an unexpected
            // video PID to old MiniClient sessions.
            const fs::path caption_copy=temp/(backend+"-caption-copy.ts");
            auto combined=base;
            append_args(combined,{"-map","0:v:0","-vf",hardware_filter,"-c:v",encoder});
            if(backend=="vaapi" && wsl_d3d12_vaapi_host())
                append_args(combined,{"-b:v","2500k"});
            append_args(combined,{"-f","null","-",
                                  "-map","0:v:0","-frames:v","12","-an","-sn","-dn",
                                  "-c:v","copy","-f","mpegts","-y",caption_copy.string()});
            test.caption_side_channel=run_hardware_test_stage(real,combined,temp,executable_dir,
                                                               stage_timeout);
            const auto records=count_binary_pattern(caption_copy,{0x47,0x41,0x39,0x34});
            if(test.caption_side_channel.state=="pass" && records>=8)
                test.caption_side_channel.diagnostic=std::to_string(records)+
                    " original-video GA94 records";
            else if(test.caption_side_channel.state=="pass") {
                test.caption_side_channel.state="fail";
                test.caption_side_channel.diagnostic="original-video output retained only "+
                    std::to_string(records)+" GA94 records";
            }
        }

        std::vector<std::string> encode={"-hide_banner","-loglevel","error"};
        const auto render_device=trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
        if(backend=="d3d12va") append_args(encode,{"-init_hw_device","d3d12va=hw","-filter_hw_device","hw"});
        else if(backend=="vaapi") append_args(encode,{"-vaapi_device",render_device});
        else if(backend=="qsv" && platform.name=="linux-x64")
            append_args(encode,{"-init_hw_device","qsv=hw,child_device="+render_device,"-filter_hw_device","hw"});
        append_args(encode,{"-f","lavfi","-i","color=black:size=320x180:rate=25","-frames:v","12","-an"});
        if(backend=="vaapi" || backend=="d3d12va") append_args(encode,{"-vf","format=nv12,hwupload"});
        append_args(encode,{"-c:v",encoder});
        if(backend=="vaapi" && wsl_d3d12_vaapi_host())
            append_args(encode,{"-b:v","2500k"});
        append_args(encode,{"-f","null","-"});
        test.encode=run_hardware_test_stage(real,encode,temp,executable_dir,stage_timeout);

        if(backend=="qsv" && platform.name=="windows-x64") {
            test.fallback_pipeline=run_hardware_test_stage(real,
                {"-hide_banner","-loglevel","error","-hwaccel","d3d11va",
                 "-hwaccel_output_format","d3d11","-i",fixture.string(),
                 "-frames:v","12","-an","-vf","hwdownload,format=nv12,scale=320:180,format=nv12",
                 "-c:v","h264_qsv","-f","null","-"},temp,executable_dir,stage_timeout);
        } else {
            test.fallback_pipeline.diagnostic="no separately validated compatibility pipeline for this backend";
        }
        results.push_back(test);
    }

    int hardware_pipeline_passes=0;
    for(const auto& result:results) if(result.name!="software" && result.pipeline.state=="pass") ++hardware_pipeline_passes;
    const auto selected=choose_backend(ini,platform,real,executable_dir/"cache"/"capabilities",log,"h264",true);
    std::cout << "{\"schemaVersion\":1,\"state\":\"complete\",\"mimVersion\":\"" << json_escape(MIM_VERSION)
              << "\",\"platform\":\"" << json_escape(platform.name)
              << "\",\"fixture\":\"captioned synthetic MPEG-2 640x360p25 to H.264\",\"selectedBackend\":\""
              << json_escape(selected) << "\",\"summary\":\"" << hardware_pipeline_passes
              << " hardware pipeline(s) passed\",\"backends\":{";
    for(size_t i=0;i<results.size();++i) {
        if(i) std::cout << ',';
        const auto& result=results[i];
        std::cout << "\"" << result.name << "\":{";
        const auto print_stage=[&](const char* name,const HardwareTestStage& stage,bool comma) {
            if(comma) std::cout << ',';
            std::cout << "\"" << name << "\":\"" << stage.state << "\"";
        };
        print_stage("decode",result.decode,false); print_stage("filter",result.filter,true);
        print_stage("encode",result.encode,true); print_stage("pipeline",result.pipeline,true);
        print_stage("captionSideChannel",result.caption_side_channel,true);
        print_stage("fallbackPipeline",result.fallback_pipeline,true);
        std::cout << ",\"diagnostics\":{\"decode\":\"" << json_escape(result.decode.diagnostic)
                  << "\",\"filter\":\"" << json_escape(result.filter.diagnostic)
                  << "\",\"encode\":\"" << json_escape(result.encode.diagnostic)
                  << "\",\"pipeline\":\"" << json_escape(result.pipeline.diagnostic)
                  << "\",\"captionSideChannel\":\"" << json_escape(result.caption_side_channel.diagnostic)
                  << "\",\"fallbackPipeline\":\"" << json_escape(result.fallback_pipeline.diagnostic) << "\"}}";
    }
    std::cout << "}}\n";
    return 0;
}

static std::string codec_for_backend(const Ini& ini, const std::string& b, const std::string& family) {
    const auto key="codec_"+family+"_"+b;
    if(family=="hevc") {
        if(b=="software") return ini.get("video",key,"libx265");
        if(b=="d3d12va") return ini.get("video",key,"hevc_d3d12va");
        return ini.get("video",key,"hevc_"+b);
    }
    if(b=="software") return ini.get("video",key,ini.get("video","codec_auto_software","libx264"));
    if(b=="d3d12va") return ini.get("video",key,ini.get("video","codec_auto_d3d12va","h264_d3d12va"));
    return ini.get("video",key,ini.get("video","codec_auto_"+b,"h264_"+b));
}

static std::optional<fs::path> input_path_from_args(const std::vector<std::string>& a) {
    auto i=find_opt(a,{"-i"}); if(!i || *i+1>=a.size()) return std::nullopt;
    auto s=a[*i+1]; if(s=="-" || s.rfind("pipe:",0)==0 || s.find("://")!=std::string::npos) return std::nullopt;
    return fs::path(s);
}

// An owned Web session may feed media over a one-use loopback HTTP socket so
// stdin remains an independent FFmpeg control channel. Never broaden this to
// remote URLs or arbitrary local HTTP endpoints.
static bool owned_loopback_media_url(const std::vector<std::string>& a) {
    auto i=find_opt(a,{"-i"});if(!i||*i+1>=a.size())return false;
    const std::string& value=a[*i+1];
    const std::string prefix="http://127.0.0.1:";
    if(value.rfind(prefix,0)!=0)return false;
    auto slash=value.find('/',prefix.size());
    if(slash==std::string::npos||slash==prefix.size()||slash-prefix.size()>5||value.size()!=slash+33)return false;
    int port=0;
    for(size_t n=prefix.size();n<slash;++n){if(!std::isdigit((unsigned char)value[n]))return false;port=port*10+(value[n]-'0');}
    if(port<1||port>65535)return false;
    for(size_t n=slash+1;n<value.size();++n)if(!std::isxdigit((unsigned char)value[n]))return false;
    return true;
}

static bool translate_local_stv(std::vector<std::string>& a, Logger& log) {
    auto i=find_opt(a,{"-i"}); if(!i || *i+1>=a.size()) return false;
    auto &u=a[*i+1];
    static const std::vector<std::string> prefixes={"stv://localhost/","stv://127.0.0.1/"};
    for(const auto& p:prefixes) {
        if(lower(u).rfind(lower(p),0)==0) {
            auto old=u; u=u.substr(p.size());
#ifndef _WIN32
            // stv://localhost//var/media/file.ts preserves the POSIX leading slash.
            if(!u.empty() && u[0] != '/' && old.size()>p.size() && old[p.size()]=='/') u="/"+u;
#endif
            log.log("translated local stv input: ",old," -> ",u);
            return true;
        }
    }
    return false;
}

static void merge_plus_flags(std::vector<std::string>& a, const std::string& add) {
    auto cur=get_opt_value(a,{"-fflags"}); std::string merged=cur.value_or("");
    for(auto token: {std::string("+genpts"),std::string("+nobuffer"),std::string("+discardcorrupt")}) {
        if(add.find(token)!=std::string::npos && merged.find(token)==std::string::npos) merged += token;
    }
    if(!merged.empty()) set_input_opt(a,{"-fflags"},"-fflags",merged);
}

static std::optional<std::string> requested_video_codec(const std::vector<std::string>& original) {
    return get_opt_value(original,{"-vcodec","-c:v","-codec:v"});
}

static bool csv_contains_ci(const std::string& csv, const std::string& value) {
    for(const auto& item:split_csv(csv)) if(ieq(item,value)) return true;
    return false;
}

// Return the hardware codec family the MIM should target when SageTV asks for a
// software transcode. No value means the job should remain stream-copy/pass-through.
static std::optional<std::string> requested_transcode_family(const Ini& ini,
                                                              const std::vector<std::string>& original) {
    auto requested=requested_video_codec(original);
    if(!requested) return std::nullopt;
    auto codec=lower(trim(*requested));
    if(codec.empty() || codec=="copy") return std::nullopt;

    if(csv_contains_ci(ini.get("transcode_map","h264_software","h264,libx264,libopenh264"),codec))
        return std::string("h264");
    if(csv_contains_ci(ini.get("transcode_map","hevc_software","hevc,h265,libx265"),codec))
        return std::string("hevc");
    if(csv_contains_ci(ini.get("transcode_map","legacy_software","mpeg4,mpeg2video"),codec))
        return lower(ini.get("transcode_map","legacy_target","h264"));

    // Backward compatibility with the original single/list trigger settings.
    auto values=split_csv(ini.get("general","hardware_trigger_values",
                                  ini.get("general","hardware_trigger_value","mpeg4")));
    for(const auto& value:values)
        if(ieq(codec,value)) return lower(ini.get("transcode_map","trigger_target","h264"));
    return std::nullopt;
}

static bool looks_like_sagetv_job(const std::vector<std::string>& original) {
    if(has_flag(original,"-stdinctrl") || has_flag(original,"-activefile") ||
       has_flag(original,"-sagetvdiscstream") ||
       has_flag(original,"-sagetvdirect")) return true;
    auto i=find_opt(original,{"-i"});
    if(i && *i+1<original.size() && lower(original[*i+1]).rfind("stv://",0)==0) return true;
    return false;
}

static void force_stream_copy(std::vector<std::string>& a, const Ini& ini) {
    // Remove options which require decode/filter/encode and would conflict with -c copy.
    remove_opt_value(a,{"-vcodec","-c:v","-codec:v"});
    remove_opt_value(a,{"-acodec","-c:a","-codec:a"});
    for(const auto& aliases : std::vector<std::vector<std::string>>{
            {"-b","-b:v"},{"-maxrate","-maxrate:v"},{"-bufsize","-bufsize:v"},
            {"-g"},{"-bf"},{"-preset"},{"-profile:v"},{"-level:v"},{"-crf"},
            {"-q:v","-qscale:v"},{"-s"},{"-vf","-filter:v"},{"-pix_fmt"},{"-r"},
            {"-fps_mode"},{"-async"},
            {"-b:a","-ab"},{"-ar"},{"-ac"},{"-af","-filter:a"}}) {
        remove_opt_value(a,aliases);
    }
    if(ini.get_bool("copy_default","video",true))
        set_output_opt(a,{"-vcodec","-c:v","-codec:v"},"-c:v","copy");
    if(ini.get_bool("copy_default","audio",true))
        set_output_opt(a,{"-acodec","-c:a","-codec:a"},"-c:a","copy");
}

static bool apply_copy_only_format_mapping(std::vector<std::string>& a,
                                           const std::vector<std::string>& original,
                                           const Ini& ini,
                                           Logger& log) {
    auto requested_format=get_output_opt_value(original,{"-f"});
    auto copy_trigger=trim(ini.get("general","copy_only_format_trigger","dvd"));
    if(!requested_format || copy_trigger.empty() || !ieq(*requested_format,copy_trigger))
        return false;

    set_output_opt(a,{"-vcodec","-c:v","-codec:v"},"-c:v",
                   ini.get("copy_only","video_codec","copy"));
    set_output_opt(a,{"-acodec","-c:a","-codec:a"},"-c:a",
                   ini.get("copy_only","audio_codec","copy"));
    auto output_format=ini.get("copy_only","output_format","mpegts");
    set_output_opt(a,{"-f"},"-f",output_format);
    log.log("compat: SageTV copy-only format ",*requested_format,
            " -> ",output_format);
    return true;
}

static bool caption_tap_gpu_eligible(const Ini& ini,const PlatformInfo& platform,
        bool claimed,bool stock_control,bool active,const std::optional<fs::path>& input,
        bool negotiated_windows=false) {
    const bool platform_enabled=platform.name=="linux-x64" ? ini.get_bool("hardware","hardware_decode",false) :
        platform.name=="windows-x64" && negotiated_windows && ini.get_bool("hardware","windows_direct_hardware_decode",false);
    // A claimed compressed-video tap preserves captions independently of the
    // decoder. Linux growing-file GPU decode remains explicit opt-in; absent
    // opt-in/claim, legacy A/53 software decode and native Windows stay intact.
    const bool active_eligible=!active || (platform.name=="linux-x64" &&
        ini.get_bool("hardware","active_file_hardware_decode",false));
    return claimed && platform_enabled && stock_control && active_eligible && input &&
        input->string()!="-" && input->string().rfind("pipe:",0)!=0 &&
        input->string().find("://")==std::string::npos &&
        ini.get_bool("hardware","direct_hardware_decode",true);
}

static std::vector<std::string> rewrite_args(const Ini& ini, const PlatformInfo& p, const fs::path& exe_dir,
                                              const fs::path& real, const fs::path& ffprobe,
                                              const std::vector<std::string>& original, Logger& log,
                                              bool& stdinctrl, bool& active, std::optional<fs::path>& input,
                                              std::string& backend, bool caption_tap_ready=false,
                                              bool negotiated_windows_push=false,
                                              bool completed_eof_requested=false) {
    std::vector<std::string> a=original;
    const bool runtime_rate_requested=has_flag(a,"-sagetvruntimebitrate");
    remove_flag(a,"-sagetvruntimebitrate");
    const bool local_media=has_flag(a,"-sagetvlocalmedia");
    remove_flag(a,"-sagetvlocalmedia");
    if(local_media&&(!runtime_rate_requested||!owned_loopback_media_url(a)))
        throw std::runtime_error("invalid owned loopback media input");

    // SageTV's bundled FFmpeg accepted a private `-priority <class>` option.
    // Upstream FFmpeg does not, and rejects every affected metadata,
    // thumbnail, and Fixed-transcode command before it opens the input. Keep
    // the requested class in `original` so the Windows launcher can apply it
    // through CreateProcessW, but never forward the private option to FFmpeg.
    // On POSIX the child already inherits SageTV/MIM scheduling priority.
    if (find_opt(a,{"-priority"})) {
        remove_opt_value(a,{"-priority"});
        log.log("compat: translated legacy SageTV -priority to child process scheduling");
    }

    // SageTV's thumbnail generator used private options from its historical
    // FFmpeg fork. Current FFmpeg has no equivalents and aborts before reading
    // the input when any of them are present. They only controlled which still
    // frame the old fork preferred; removing them preserves the requested
    // one-frame MJPEG output and lets the existing key-frame/fallback commands
    // complete.
    const bool legacy_thumbnail_options = has_flag(a,"-minpixvar") ||
        has_flag(a,"-minpixnumframes") || has_flag(a,"-minpixenergy");
    if (legacy_thumbnail_options) {
        remove_opt_value(a,{"-minpixvar","-minpixnumframes","-minpixenergy"});
        log.log("compat: removed obsolete SageTV thumbnail frame-selection options");

        // SageTV's bundled FFmpeg crop filter parsed four numeric arguments
        // as x:y:w:h and treated zero width/height as the remaining input.
        // Current FFmpeg parses them as w:h:x:y, so the stock thumbnail value
        // crop=0:8:0:0 becomes an invalid zero-width image. Translate only the
        // exact stock value, and only inside the already recognized legacy
        // thumbnail command.
        auto thumbnail_vf=find_opt(a,{"-vf","-filter:v"});
        if (thumbnail_vf && *thumbnail_vf+1<a.size()) {
            const std::string old_crop="crop=0:8:0:0";
            auto crop_pos=a[*thumbnail_vf+1].find(old_crop);
            if (crop_pos!=std::string::npos) {
                a[*thumbnail_vf+1].replace(crop_pos,old_crop.size(),
                                            "crop=iw:ih-8:0:8");
                log.log("compat: translated legacy SageTV thumbnail crop order");
            }
        }

        // The same historical thumbnail command may request the removed
        // global -deinterlace switch. Preserve that behavior with FFmpeg's
        // current yadif filter, prepending it to SageTV's crop/scale chain.
        // Restrict this rewrite to the recognized private-thumbnail command
        // so unrelated ffmpeg invocations remain transparent passthrough.
        if (has_flag(a,"-deinterlace")) {
            remove_flag(a,"-deinterlace");
            auto vf=find_opt(a,{"-vf","-filter:v"});
            if (vf && *vf+1<a.size()) {
                if (lower(a[*vf+1]).rfind("yadif",0)!=0)
                    a[*vf+1]="yadif,"+a[*vf+1];
            } else {
                set_output_opt(a,{"-vf","-filter:v"},"-vf","yadif");
            }
            log.log("compat: translated legacy thumbnail -deinterlace to yadif");
        }
    }

    // Current FFmpeg replaced the global -vsync option with the per-output
    // -fps_mode option. SageTV still emits numeric -vsync values for imported
    // video thumbnails and several legacy transcode profiles. Translate the
    // established values before any early passthrough return so metadata and
    // thumbnail jobs remain valid on FFmpeg 9 as well as mapped transcodes.
    for (size_t i=0; i+1<a.size(); ++i) {
        if (a[i]!="-vsync") continue;
        a[i]="-fps_mode";
        if (a[i+1]=="-1") a[i+1]="auto";
        else if (a[i+1]=="0" || ieq(a[i+1],"drop")) a[i+1]="passthrough";
        else if (a[i+1]=="1") a[i+1]="cfr";
        else if (a[i+1]=="2") a[i+1]="vfr";
        log.log("compat: translated legacy -vsync to -fps_mode ",a[i+1]);
    }

    // SageTV's historical transcoder calls `-dumpmetadata -v 2 -i <file>`.
    // -dumpmetadata was a SageTV-only FFmpeg customization and does not exist
    // in current upstream FFmpeg.  Passing it through causes an immediate
    // "Option not found" (exit code 8), so SageTV receives no Input/Stream
    // description and reports FORMATERROR.  For modern FFmpeg, remove the
    // private flag and force INFO logging so av_dump_format() emits the same
    // Input/Duration/Stream text SageTV's format parser consumes.
    if (has_flag(a,"-dumpmetadata")) {
        remove_flag(a,"-dumpmetadata");
        remove_opt_value(a,{"-v","-loglevel"});
        a.insert(a.begin(),{"-loglevel","info"});
        stdinctrl=false; active=false; input=input_path_from_args(a); backend="metadata";
        log.log("compat: SageTV -dumpmetadata -> modern FFmpeg input probe at loglevel=info");
        return a;
    }

    if (is_management_call(a)) {
        remove_flag(a,"-sagetvresponsivehls");
        stdinctrl=false; active=false; input.reset(); backend="passthrough";
        return a;
    }
    const bool sagetv_job=looks_like_sagetv_job(original);
    const bool disc_stream=has_flag(a,"-sagetvdiscstream");
    const bool direct_stream=has_flag(a,"-sagetvdirect");
    // Only the negotiated owned segment/M3U8 profile may alter HLS encoder
    // boundaries. Always consume the private flag, including rejected scopes.
    const auto hls_format=get_output_opt_value(a,{"-f"});
    const auto hls_list=get_opt_value(a,{"-segment_list_type"});
    const bool responsive_hls=direct_stream && has_flag(a,"-sagetvresponsivehls")
        && hls_format && ieq(*hls_format,"segment")
        && hls_list && ieq(*hls_list,"m3u8");
    remove_flag(a,"-sagetvresponsivehls");
    // Consume this private Direct-session option in the same pass that reads
    // it. Keeping the read and erase atomic avoids ever forwarding a plugin
    // control option to upstream FFmpeg, including on the Windows CRT argv
    // path. A missing value is treated as Auto and the dangling flag is still
    // removed so playback fails safe instead of reaching FFmpeg with an
    // unknown option.
    std::string direct_deinterlace="auto";
    for(size_t i=0;i<a.size();) {
        if(lower(a[i])=="-sagetvdeinterlace") {
            if(i+1<a.size()) {
                direct_deinterlace=lower(trim(a[i+1]));
                a.erase(a.begin()+i,a.begin()+i+2);
            } else {
                a.erase(a.begin()+i);
            }
            continue;
        }
        ++i;
    }
    if(direct_deinterlace!="auto" && direct_deinterlace!="on" &&
       direct_deinterlace!="off") {
        log.log("WARNING invalid Direct deinterlace policy '",direct_deinterlace,
                "'; using auto");
        direct_deinterlace="auto";
    }
    remove_flag(a,"-sagetvdiscstream");
    remove_flag(a,"-sagetvdirect");
    if(disc_stream) log.log("compat: SageTV DVD VM stream transform enabled");
    if(direct_stream) log.log("compat: SageTV plugin-owned direct media session enabled");
    stdinctrl=has_flag(a,"-stdinctrl"); active=has_flag(a,"-activefile");
    remove_flag(a,"-stdinctrl"); remove_flag(a,"-activefile");
    translate_local_stv(a,log);
    input=input_path_from_args(a);
    auto transcode_family=sagetv_job ? requested_transcode_family(ini,original) : std::optional<std::string>{};
    if(lower(ini.get("general","mode","passthrough"))=="always" && !transcode_family)
        transcode_family=lower(ini.get("transcode_map","trigger_target","h264"));
    const bool triggered=transcode_family.has_value();

    if(active && ini.get_bool("active_file","enabled",true)) {
        auto strategy=lower(ini.get("active_file","strategy","stock_follow"));
        if(strategy=="stock_follow") {
            auto ip=find_opt(a,{"-i"});
            if(ip && *ip+1<a.size() && a[*ip+1].find("://")==std::string::npos) {
                a.insert(a.begin()+*ip,{"-follow","1"});
            } else log.log("WARNING activefile stock_follow cannot be applied to non-local/stv input");
        } else if(strategy!="disabled") {
            log.log("WARNING active_file strategy '",strategy,"' not implemented in v0.4.7; treating as disabled");
        }
    }

    // v0.3 policy: recognized SageTV media jobs COPY by default. Hardware transcoding
    // happens only when SageTV explicitly requests a configured trigger codec.
    // Unrelated/normal ffmpeg invocations remain transparent passthrough.
    if(!triggered) {
        // Web already builds its native QSV pipeline. Preserve its decoder,
        // filters, cadence and container, but honor explicitly negotiated rate
        // control even though no legacy-codec mapping is needed.
        const auto native_codec=requested_video_codec(a);
        const auto native_rate=get_output_opt_value(a,{"-b:v","-b"});
        const auto native_bps=native_rate?parse_bitrate_bps(*native_rate):std::optional<long long>{};
        if(runtime_rate_requested && native_codec && native_rate_capability(p.name,*native_codec,real,exe_dir/"cache/capabilities",log)
           && (local_media||(input && input->string()!="-" && input->string().rfind("pipe:",0)!=0))
           && native_bps && *native_bps>=250000 && *native_bps<=50000000
           && ini.get_bool("stdinctrl","runtime_bitrate_control",false)
           && (!intel185_open_gop_driver() ||
               intel185_completed_gpu_rate_profile(ini,a,active,completed_eof_requested) ||
               (!active && !has_flag(a,"-hwaccel") &&
                !ini.get_bool("closed_captions","preserve_a53cc",true) &&
                apply_intel185_software_rate_profile(a,true)))) {
            backend=*native_codec=="h264_nvenc"?"nvenc":*native_codec=="h264_amf"?"amf":*native_codec=="h264_vaapi"?"vaapi":"qsv";stdinctrl=true;
            if(!has_flag(a,"-sagetvratectrl"))a.insert(a.begin(),"-sagetvratectrl");
            if(backend=="amf")a.insert(a.begin(),"-sagetvamfratectrl");
            remove_flag(a,"-nostdin");
            remove_opt_value(a,{"-v","-loglevel"});a.insert(a.begin(),{"-loglevel","verbose"});
            set_output_opt(a,{"-maxrate","-maxrate:v"},"-maxrate",*native_rate);
            set_output_opt(a,{"-bufsize","-bufsize:v"},"-bufsize",*native_rate);
            set_output_opt(a,{"-bf"},"-bf","0");
            if(backend=="nvenc") {
                set_output_opt(a,{"-rc"},"-rc","cbr");
                set_output_opt(a,{"-rc-lookahead"},"-rc-lookahead","0");
                set_output_opt(a,{"-zerolatency"},"-zerolatency","1");
            } else if(backend=="amf") {
                set_output_opt(a,{"-rc"},"-rc","cbr");
                set_output_opt(a,{"-usage"},"-usage","lowlatency");
                set_output_opt(a,{"-quality"},"-quality","speed");
                set_output_opt(a,{"-forced_idr"},"-forced_idr","1");
            } else if(backend=="vaapi") {
                set_output_opt(a,{"-sagetv_runtime_rate"},"-sagetv_runtime_rate","1");
                set_output_opt(a,{"-rc_mode"},"-rc_mode","CBR");
                set_output_opt(a,{"-refs"},"-refs","1");
            } else {
            set_output_opt(a,{"-look_ahead"},"-look_ahead","0");
            set_output_opt(a,{"-async_depth"},"-async_depth","1");
            // MIM-QSV-002: do not let the SDK silently replace an owned
            // adaptive budget with its resolution-dependent bitrate floor.
            set_output_opt(a,{"-bitrate_limit"},"-bitrate_limit","0");
            }
            return a;
        }
        auto action=lower(ini.get("general","default_sagetv_action","copy"));
        if(sagetv_job && action=="copy") {
            backend="copy";
            force_stream_copy(a,ini);
            // Stock MiniPlayer can omit -vcodec on its legacy `-f dvd`
            // transcode command. That is still a copy/remux candidate under
            // the configured policy, but modern FFmpeg cannot mux copied
            // H.264 into a DVD program stream. Apply the established
            // dvd->mpegts compatibility mapping before returning. Previously
            // this mapping was reachable only when a video-codec trigger was
            // present, so the stock command exited before emitting any bytes.
            apply_copy_only_format_mapping(a,original,ini,log);
            log.log("policy: SageTV job did not match a transcode trigger -> stream copy");
            return a;
        }
        backend="passthrough";
        return a;
    }

    // SageTV commonly supplies numeric -v 3, which suppresses even useful
    // modern FFmpeg diagnostics.  Use a configurable error-level log for
    // mapped transcodes; stderr is still passed through unchanged and may also
    // be mirrored into the MIM log by run_child_posix().
    auto transcode_loglevel=trim(ini.get("logging","ffmpeg_transcode_loglevel","error"));
    if(!transcode_loglevel.empty()) {
        remove_opt_value(a,{"-v","-loglevel"});
        a.insert(a.begin(),{"-loglevel",transcode_loglevel});
    }

    // SageTV's built-in MiniPlayer profile still supplies a number of legacy
    // FFmpeg-2/3 era encode controls.  The known-working shell wrapper rebuilt
    // the transcode command and intentionally did not forward these.  Current
    // FFmpeg rejects some combinations (notably -vsync 0 together with -r),
    // while the remaining MPEG4-era knobs do not apply to QSV/NVENC/VAAPI.
    // Strip them only for an actual mapped transcode; copy/passthrough jobs are
    // left untouched.
    remove_opt_value(a,{"-vsync","-fps_mode"});
    remove_opt_value(a,{"-async"});
    remove_opt_value(a,{"-rc_init_cplx"});
    remove_opt_value(a,{"-mbd"});
    remove_opt_value(a,{"-minrate","-minrate:v"});
    remove_opt_value(a,{"-muxrate"});
    remove_flag(a,"-deinterlace");

    // Preserve the original helper script's DVD/remux shortcut.
    if(apply_copy_only_format_mapping(a,original,ini,log)) {
        backend="copy";
        return a;
    }

    // Probe cache: completed, unchanged recordings may use a smaller discovery
    // probe after a background ffprobe has validated the exact file stamp.
    // Never use that shortcut for an active/growing input. The cache records
    // only that video existed; it does not inject FFprobe's stream metadata
    // into FFmpeg. A reduced 64 KiB/128-packet probe on a later active start
    // could therefore miss audio or video depending on current TS packet order.
    if(input && native_file_exists(*input) && ini.get_bool("probe_cache","enabled",true)) {
        ProbeCache pc{exe_dir/ini.get("probe_cache","directory","cache/probe"),&log};
        bool hit=!active && pc.hit(*input);
        long long normal_probe=ini.get_ll("input","probesize",524288), normal_an=ini.get_ll("input","analyzeduration",500000);
        // -follow 1 prevents the growing file from reaching a real EOF during
        // stream discovery. A small normal probe can therefore identify the
        // MPEG-2 PID but fail to obtain width/height, after which FFmpeg maps
        // only audio for the entire job. Active inputs need their own bounded
        // probe window; completed files may still use the faster cache path.
        if(active) {
            normal_probe=ini.get_ll("active_file","probesize",5000000);
            normal_an=ini.get_ll("active_file","analyzeduration",5000000);
        }
        if(hit) {
            set_input_opt(a,{"-probesize"},"-probesize",std::to_string(ini.get_ll("probe_cache","cached_probesize",524288)));
            set_input_opt(a,{"-analyzeduration"},"-analyzeduration",std::to_string(ini.get_ll("probe_cache","cached_analyzeduration",500000)));
            set_input_opt(a,{"-max_probe_packets"},"-max_probe_packets",std::to_string(ini.get_ll("probe_cache","cached_max_probe_packets",1024)));
            if(ini.get_bool("probe_cache","skip_duration_probe",true) && likely_mpegts(*input)) set_input_opt(a,{"-skip_estimate_duration_from_pts"},"-skip_estimate_duration_from_pts","1");
            log.log("probe-cache HIT input=",input->string());
        } else {
            set_input_opt(a,{"-probesize"},"-probesize",std::to_string(normal_probe));
            set_input_opt(a,{"-analyzeduration"},"-analyzeduration",std::to_string(normal_an));
            if(!active && native_file_exists(ffprobe))
                pc.populate_async(ffprobe,*input,normal_probe,normal_an);
            if(active)
                log.log("probe-cache BYPASS active probe_bytes=",normal_probe,
                        " analyze_us=",normal_an," input=",input->string());
            else
                log.log("probe-cache MISS input=",input->string());
        }
    } else {
        if(lower(ini.get("input","probesize_mode","override"))=="override") set_input_opt(a,{"-probesize"},"-probesize",ini.get("input","probesize","524288"));
        if(lower(ini.get("input","analyzeduration_mode","override"))=="override") set_input_opt(a,{"-analyzeduration"},"-analyzeduration",ini.get("input","analyzeduration","500000"));
    }

    // MIM-PROBE-001: a TS recording may begin before its first MPEG sequence
    // header. The former 0.5s analysis window could identify the video PID but
    // not its format/cadence, leaving FFmpeg to use the 90kHz transport clock
    // as FPS (VAAPI then submitted 65535/1 to rate control and failed with
    // VA_STATUS_ERROR_ENCODING_ERROR). A probe-cache hit is not stream metadata
    // injection. Keep a bounded discovery floor on both cold/cached file TS
    // encodes, preserving larger budgets. Copy returned above; unknown stdin
    // and non-TS inputs retain their existing policies. Never guess output FPS.
    if(input && likely_mpegts(*input)) {
        auto analysis=get_opt_value(a,{"-analyzeduration"});
        if(analysis && parse_ll(*analysis,0)>0 && parse_ll(*analysis,0)<5000000) {
            set_input_opt(a,{"-analyzeduration"},"-analyzeduration","5000000");
            log.log("compat: MPEG-TS encode discovery floor analyze_us=5000000; no FPS override");
        }
    }
    if(lower(ini.get("input","fflags_mode","append"))=="append") merge_plus_flags(a,ini.get("input","fflags","+genpts+discardcorrupt"));
    if(lower(ini.get("input","thread_queue_size_mode","override"))=="override") set_input_opt(a,{"-thread_queue_size"},"-thread_queue_size",ini.get("input","thread_queue_size","8192"));
    if(lower(ini.get("input","max_delay_mode","override"))=="override") set_input_opt(a,{"-max_delay"},"-max_delay",ini.get("input","max_delay","500000"));
    if(active && input && likely_mpegts(*input) && ini.get_ll("input","mpegts_resync_size",0)>0) set_input_opt(a,{"-resync_size"},"-resync_size",ini.get("input","mpegts_resync_size","1048576"));
    // Directly seeking into broadcast MPEG-2 TS can land between sequence
    // headers. On the commissioned Intel host that produced invalid 0x0 MPEG-2
    // frames and eventually crashed FFmpeg's QSV transcode after a MiniPlayer
    // FF/REW. Seek a few seconds earlier and discard that bounded preroll on
    // the output side so the decoder reaches a clean GOP before emitting data.
    add_completed_mpegts_seek_preroll(a,ini,input,active,log);
    if(ini.get_bool("seek","fast_seek",false)) { auto pos=input_option_pos(a); a.insert(a.begin()+pos,"-noaccurate_seek"); }

    const auto family=transcode_family.value_or("h264");
    const bool active_hardware_encode=ini.get_bool("hardware","active_file_hardware_encode",true);
    if(active && !active_hardware_encode)
        log.log("compat: active-file hardware encode disabled; selecting software without GPU preflight");
    const bool preserve_a53cc=ini.get_bool("closed_captions","preserve_a53cc",true);
    const bool intel185_direct=direct_stream && p.name=="linux-x64" && intel185_open_gop_driver();
    // This staged driver is qualified for software decode into H.264 VAAPI
    // without native captions. Keep software HEVC and caption-preserving
    // software paths available when the caller permits software fallback.
    // The completed-file EOF profile has an explicitly reserved original-video
    // caption tap. It need not force software video encoding merely to retain
    // A/53. A missing tap is refused before launch below; legacy Direct/live
    // and every other driver keep the established software policy.
    const bool completed_eof_direct_captions=completed_eof_requested && direct_stream &&
        !active && family=="h264" && has_flag(original,"-stdinctrl") && input &&
        ini.get_bool("stdinctrl","intel185_completed_eof_loop",true) &&
        mesa_d3d12_completed_eof_host();
    // The completed Direct path already copies the original MPEG-2 video to
    // its caption tap. Sending the same A/53 side data into the WSL VAAPI
    // H.264 encoder is unnecessary and can fault Mesa before the first
    // segment. Keep the tap mandatory; only omit the duplicate in-band copy.
    const bool in_band_caption_required=preserve_a53cc&&!completed_eof_direct_captions;
    const bool intel185_direct_software=intel185_direct &&
        (family!="h264" || (preserve_a53cc && !completed_eof_direct_captions));
    if(intel185_direct_software)
        log.log("Intel185 staged Direct: software required for HEVC or in-band captions");
    backend=choose_backend(ini,p,real,exe_dir/"cache/capabilities",log,family,
                           (!active || active_hardware_encode) && !intel185_direct_software);
    if(backend=="unavailable") {
        if(ini.get("session","encoder_policy","server")!="server" ||
           ini.get("session","hardware_backend","auto")!="auto")
            throw std::runtime_error("requested_encoder_unavailable");
        auto fallback=lower(ini.get("transcode_map","on_encoder_unavailable","passthrough"));
        log.log("WARNING no encoder available for requested transcode family=",family," fallback=",fallback);
        if(fallback=="copy") {
            backend="copy";
            force_stream_copy(a,ini);
            return a;
        }
        backend="passthrough";
        return a;
    }

    // Some QSV drivers repeatedly reinitialize VA-API when encoding a newly
    // growing MPEG-TS input. FFmpeg keeps producing audio in that state, which
    // leaves the MiniClient stuck on an audio-only Matroska stream. Permit live
    // jobs to use the deterministic software encoder while retaining the
    // selected GPU backend for completed/prerecorded files.
    // The custom FFmpeg rate-control hook is only needed for an actual encode job.
    if(stdinctrl && ini.get_bool("stdinctrl","enabled",true))
        a.insert(a.begin(),"-sagetvratectrl");

    // Hardware MPEG-2 decoders commonly drop AV_FRAME_DATA_A53_CC before the
    // encoder can write it as H.264 user data. Preserve the decoded A/53 frame
    // side data in system memory for every GPU encoder. Deinterlace/scale then
    // uploads the video frames to QSV/VAAPI/NVENC, so video encoding remains on
    // the selected GPU while captions follow FFmpeg's native -a53cc path.
    // qsv_software_decode remains a backward-compatible per-backend override;
    // caption_software_decode is the new cross-vendor default.
    const bool caption_decode_policy=ini.has("closed_captions","caption_software_decode")
        ? ini.get_bool("closed_captions","caption_software_decode",true)
        : (backend=="qsv" && ini.get_bool("closed_captions","qsv_software_decode",true));
    // Negotiated plugin-owned Direct Transcode has a second, stream-copy output
    // of the original compressed video feeding the Standard plugin's bounded
    // caption parser. An owned DVD transform likewise carries authored
    // subpictures through an explicitly mapped subtitle output instead of
    // relying on MPEG-2 A/53 frame side data. Neither path therefore needs the
    // legacy Fixed caption-safe software decoder. Keep that established policy
    // for ordinary Fixed, but give both owned transports the separately gated
    // full-GPU decode/filter/encode policy.
    // Windows QSV drivers can pass the small encoder preflight yet reject the
    // D3D surface pool required by hardware MPEG-2 decode + deinterlace at the
    // first real 1080i frame (notably Haswell reports texture error 80070057).
    // Keep the generally validated full-GPU owned path on Linux.  On Windows,
    // default to software decode/deinterlace feeding the selected hardware
    // encoder; an operator may explicitly enable the full-GPU path after the
    // Hardware Test and representative interlaced media both pass.
    const bool windows_owned_hardware_decode=
        ini.get_bool("hardware","windows_direct_hardware_decode",false);
    // An explicit Direct `off` request removes the failing Windows VPP stage.
    // The validated Haswell path can then keep QSV decode and encode active.
    // Auto/On retain the conservative Windows software-decode/deinterlace
    // fallback unless the operator has enabled the broader INI override.
    const bool direct_deinterlace_off=direct_stream && direct_deinterlace=="off";
    // A claimed optional caption tap carries original compressed video, just
    // like owned Direct/HLS. An explicitly enabled Linux growing local Fixed
    // encode may use it too. Without the actual claim, legacy A/53
    // preservation stays authoritative; installing the plugin alone is inert.
    const bool caption_tap_hardware_decode=caption_tap_gpu_eligible(ini,p,
        caption_tap_ready,has_flag(original,"-stdinctrl"),active,input,negotiated_windows_push);
    const bool owned_hardware_decode=(direct_stream || disc_stream || caption_tap_hardware_decode) &&
        ini.get_bool("hardware","direct_hardware_decode",true) &&
        (p.name!="windows-x64" || windows_owned_hardware_decode ||
         direct_deinterlace_off);
    const bool force_caption_software_decode=preserve_a53cc && caption_decode_policy &&
        !owned_hardware_decode &&
        (backend=="qsv" || backend=="nvenc" || backend=="vaapi");
    const bool configured_hardware_decode=(direct_stream || disc_stream || caption_tap_hardware_decode)
        ? owned_hardware_decode
        : ini.get_bool("hardware","hardware_decode",false);
    const bool intel185_direct_vaapi=intel185_direct && backend=="vaapi";
    const bool hardware_decode=configured_hardware_decode && !force_caption_software_decode &&
        !intel185_direct_vaapi && (!active || ini.get_bool("hardware","active_file_hardware_decode",false));
    if(intel185_direct_vaapi) {
        remove_opt_value(a,{"-a53cc"});
        set_output_opt(a,{"-sei"},"-sei","-a53_cc");
        if(!get_opt_value(a,{"-filter_threads"}))a.insert(a.begin(),{"-filter_threads","1"});
        log.log("Intel185 staged Direct: software decode and VAAPI H.264");
    }
    if(force_caption_software_decode && configured_hardware_decode)
        log.log("compat: ",backend," uses caption-preserving software decode with hardware filter/encode");
    if(active && configured_hardware_decode && !hardware_decode)
        log.log("compat: active-file uses software decode with ",backend," encode");

    // QSV encode needs a device context even when decoding stays in software.
    // Keep device initialization separate from hardware_decode so the safe
    // software-decode -> QSV-encode path works. The Linux syntax below is the
    // form validated on the Ubuntu 26.04 SageTV runtime with oneVPL 2.x.
    if (backend=="qsv") {
#ifndef _WIN32
        auto dev=trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
        if(!dev.empty()) {
            remove_opt_value(a,{"-init_hw_device"});
            auto pos=input_option_pos(a);
            a.insert(a.begin()+pos,{"-init_hw_device","qsv:hw,child_device="+dev});
        }
#endif
        if(hardware_decode) {
            set_input_opt(a,{"-hwaccel"},"-hwaccel","qsv");
            set_input_opt(a,{"-hwaccel_device"},"-hwaccel_device","hw");
            set_input_opt(a,{"-hwaccel_output_format"},"-hwaccel_output_format","qsv");
        } else {
            remove_opt_value(a,{"-hwaccel"});
            remove_opt_value(a,{"-hwaccel_device"});
            remove_opt_value(a,{"-hwaccel_output_format"});
        }
    } else if (hardware_decode && backend=="nvenc") {
        set_input_opt(a,{"-hwaccel"},"-hwaccel","cuda");
        set_input_opt(a,{"-hwaccel_output_format"},"-hwaccel_output_format","cuda");
    } else if (backend=="vaapi") {
        auto dev=trim(ini.get("hardware","linux_render_device","/dev/dri/renderD128"));
        // VAAPI encoding requires a device even when input decoding remains in
        // software. -vaapi_device provides the hardware frames context used by
        // the upload filter and encoder; -hwaccel_device alone is insufficient
        // for the software-decode -> VAAPI-encode path.
        if(!dev.empty()) set_input_opt(a,{"-vaapi_device"},"-vaapi_device",dev);
        if(hardware_decode) {
            set_input_opt(a,{"-hwaccel"},"-hwaccel","vaapi");
            set_input_opt(a,{"-hwaccel_output_format"},"-hwaccel_output_format","vaapi");
            if(!dev.empty()) set_input_opt(a,{"-hwaccel_device"},"-hwaccel_device",dev);
        }
    }

    auto expand_filter_size=[](std::string text,const std::string& width,const std::string& height){
        auto replace_all=[](std::string& value,const std::string& from,const std::string& to){
            size_t p=0;
            while((p=value.find(from,p))!=std::string::npos){
                value.replace(p,from.size(),to);
                p+=to.size();
            }
        };
        replace_all(text,"%w%",width);
        replace_all(text,"%h%",height);
        return text;
    };
    auto requested_size=get_opt_value(a,{"-s"});
    std::string requested_width,requested_height;
    if(requested_size) {
        auto x=lower(*requested_size).find('x');
        if(x!=std::string::npos && x>0 && x+1<requested_size->size()) {
            requested_width=requested_size->substr(0,x);
            requested_height=requested_size->substr(x+1);
        }
    }
    const auto effective_deinterlace=direct_stream
        ? direct_deinterlace : lower(ini.get("filters","deinterlace","auto"));
    auto apply_hardware_filter=[&](const std::string& prefix,
                                   const std::string& default_no_scale,
                                   const std::string& default_scale){
        std::string vf;
        if(effective_deinterlace=="off") {
            if(!requested_width.empty() && !requested_height.empty()) {
                if(prefix=="qsv") vf="scale_qsv=w=%w%:h=%h%";
                else if(prefix=="nvenc") vf="scale_cuda=w=%w%:h=%h%";
                else if(prefix=="vaapi") vf="scale_vaapi=w=%w%:h=%h%";
                vf=expand_filter_size(vf,requested_width,requested_height);
                remove_opt_value(a,{"-s"});
            }
            remove_opt_value(a,{"-vf","-filter:v"});
            if(!trim(vf).empty()) set_output_opt(a,{"-vf","-filter:v"},"-vf",vf);
            return;
        }
        if(!requested_width.empty() && !requested_height.empty()) {
            vf=expand_filter_size(ini.get("filters",prefix+"_scale",default_scale),
                                  requested_width,requested_height);
            remove_opt_value(a,{"-s"});
        } else {
            vf=ini.get("filters",prefix+"_no_scale",default_no_scale);
        }
        if(!trim(vf).empty()) set_output_opt(a,{"-vf","-filter:v"},"-vf",vf);
    };

    // Restore backend-native deinterlace/scale filters when the decoder emits
    // hardware frames. Software filters cannot consume QSV/CUDA/VAAPI frames
    // and were the source of silent/no-video startup failures on non-QSV GPUs.
    if(backend=="qsv" && hardware_decode) {
        apply_hardware_filter("qsv","deinterlace_qsv",
                              "deinterlace_qsv,scale_qsv=w=%w%:h=%h%");
    } else if(backend=="qsv") {
        // h264_qsv accepts NV12 system-memory frames and performs its own
        // upload. Keep deinterlace/scale in software when decoding in software.
        // The former hwupload+scale_qsv chain ran at almost exactly realtime
        // on growing 1080i MPEG-2 input and intermittently delivered audio
        // before any video. Feeding system-memory NV12 to the same QSV encoder
        // preserves A/53 side data and leaves substantially more live headroom.
        std::string vf;
        if(!requested_width.empty() && !requested_height.empty()) {
            vf=effective_deinterlace=="off"
                ? expand_filter_size("scale=w=%w%:h=%h%,format=nv12",
                                     requested_width,requested_height)
                : expand_filter_size(ini.get("filters","qsv_software_scale",
                    "yadif=deint=interlaced,scale=w=%w%:h=%h%,format=nv12"),
                    requested_width,requested_height);
            remove_opt_value(a,{"-s"});
        } else {
            vf=effective_deinterlace=="off" ? "format=nv12" :
                ini.get("filters","qsv_software_no_scale",
                        "yadif=deint=interlaced,format=nv12");
        }
        if(!trim(vf).empty()) set_output_opt(a,{"-vf","-filter:v"},"-vf",vf);
    } else if(backend=="nvenc" && hardware_decode) {
        apply_hardware_filter("nvenc","yadif_cuda=deint=interlaced",
                              "yadif_cuda=deint=interlaced,scale_cuda=w=%w%:h=%h%");
    } else if(backend=="software" || (!hardware_decode && backend=="nvenc") ||
              (p.name=="windows-x64" && backend=="amf" &&
               !get_opt_value(a,{"-hwaccel_output_format"}))) {
        // MIM-DEINT-001: consuming legacy -deinterlace above is not enough.
        // Caption-safe NVENC and software encoders accept system-memory
        // frames, but neither encoder deinterlaces them. Native AMF also
        // accepts system-memory input and does not deinterlace it. Exclude
        // caller-owned hardware surfaces; do not guess a download bridge.
        // Reuse the existing
        // software templates; never replace an explicit caller filter or
        // introduce filtering into Copy/native passthrough jobs. Off retains
        // ordinary scale/-s behavior. Hardware CUDA keeps its separate path.
        if(effective_deinterlace!="off" &&
           !get_output_opt_value(a,{"-vf","-filter:v"})) {
            std::string vf;
            if(!requested_width.empty() && !requested_height.empty()) {
                vf=expand_filter_size(ini.get("filters","software_scale",
                    "yadif=deint=interlaced,scale=w=%w%:h=%h%"),
                    requested_width,requested_height);
                if(!trim(vf).empty()) remove_opt_value(a,{"-s"});
            } else {
                vf=ini.get("filters","software_no_scale","yadif=deint=interlaced");
            }
            if(!trim(vf).empty()) set_output_opt(a,{"-vf","-filter:v"},"-vf",vf);
        }
    } else if(backend=="vaapi" && hardware_decode) {
        apply_hardware_filter("vaapi","deinterlace_vaapi=auto=1",
                              "deinterlace_vaapi=auto=1,scale_vaapi=w=%w%:h=%h%");
    } else if(backend=="vaapi") {
        // VAAPI encoders accept hardware frames only. Upload software-decoded
        // frames explicitly, optionally scaling on the GPU. Without this chain
        // h264_vaapi/hevc_vaapi fails before emitting a video packet.
        std::string vf;
        if(!requested_width.empty() && !requested_height.empty()) {
            vf=effective_deinterlace=="off"
                ? "format=nv12,hwupload,scale_vaapi=w=%w%:h=%h%"
                : ini.get("filters","vaapi_software_scale",
                    "yadif=deint=interlaced,format=nv12,hwupload,scale_vaapi=w=%w%:h=%h%");
            if(wsl_vaapi_software_resize(vf,family=="h264"&&wsl_d3d12_vaapi_host()&&
                    !get_output_opt_value(a,{"-vf","-filter:v"})))
                log.log("compat: WSL D3D12 VAAPI encode-only CPU resize before upload");
            vf=expand_filter_size(vf,requested_width,requested_height);
            remove_opt_value(a,{"-s"});
        } else {
            vf=effective_deinterlace=="off" ? "format=nv12,hwupload" :
                ini.get("filters","vaapi_software_no_scale",
                        "yadif=deint=interlaced,format=nv12,hwupload");
        }
        if(!trim(vf).empty()) set_output_opt(a,{"-vf","-filter:v"},"-vf",vf);
    }

    auto codec=codec_for_backend(ini,backend,family);
    set_output_opt(a,{"-vcodec","-c:v","-codec:v"},"-c:v",codec);
    // FIXED-002: MPEG-TS seek preroll can accumulate A/53 tuples on the
    // first decoded frame. H.264 VAAPI's packed extra-header buffer is only
    // 8192 bits, so that burst fails ENOSPC before the replacement publishes
    // any media. Repack valid caption tuples at the actual output cadence;
    // do not disable captions, invent FPS, download GPU pixels or switch
    // encoders. ccrepack operates on frame side data, including VAAPI frames.
    if(codec=="h264_vaapi" && in_band_caption_required) {
        auto vf=get_output_opt_value(a,{"-vf","-filter:v"}).value_or("");
        if(vf.find("ccrepack")==std::string::npos) {
            if(!trim(vf).empty()) vf+=",";
            vf+="ccrepack";
            set_output_opt(a,{"-vf","-filter:v"},"-vf",vf);
        }
        log.log("compat: VAAPI H.264 caption tuples repacked before encode");
    }
    // One encoder, file input only: FFmpeg's stdin control cannot share raw
    // media on pipe:0. Other backends/platforms retain ordinary playback.
    if(runtime_rate_requested && native_rate_capability(p.name,codec,real,exe_dir/"cache/capabilities",log)
       && ((backend=="qsv"&&codec=="h264_qsv")||(backend=="nvenc"&&codec=="h264_nvenc")||(backend=="amf"&&codec=="h264_amf")||(backend=="vaapi"&&codec=="h264_vaapi"))
       && (local_media||(input && input->string()!="-" && input->string().rfind("pipe:",0)!=0))
       && ini.get_bool("stdinctrl","runtime_bitrate_control",false)
       && (!intel185_open_gop_driver() || (intel185_direct_vaapi && !hardware_decode && !active))) {
        stdinctrl=true;
        if(!has_flag(a,"-sagetvratectrl"))a.insert(a.begin(),"-sagetvratectrl");
        if(backend=="amf")a.insert(a.begin(),"-sagetvamfratectrl");
        if(backend=="vaapi")set_output_opt(a,{"-sagetv_runtime_rate"},"-sagetv_runtime_rate","1");
        remove_opt_value(a,{"-v","-loglevel"});a.insert(a.begin(),{"-loglevel","verbose"});
    }
    // WEB-043 equivalent: QSV forced I-frames need not be IDR. Apply only to
    // the actual mapped QSV encoder; software/fallback/other GPUs retain their
    // own codec options. Ordinary Fixed, Direct legacy and Copy are unchanged.
    if(responsive_hls && backend=="qsv" && codec=="h264_qsv")
        set_output_opt(a,{"-forced_idr"},"-forced_idr","1");

    // MIM-QSV-001: Intel oneVPL26.1.2's asynchronous H.264 worker can
    // SIGSEGV with A/53 SEI on system-memory input (independently reproduced
    // with the installed engine, no client). Synchronize each submitted frame
    // before reusing its caption/control storage. Keep captions, GPU encoding,
    // bitrate/VBV, cadence and filters; do not silently select software encode
    // or change native passthrough, other codecs/vendors or hardware frames.
    if(p.name=="linux-x64" && codec=="h264_qsv" && preserve_a53cc && !hardware_decode) {
        set_output_opt(a,{"-async_depth"},"-async_depth","1");
        log.log("compat: QSV caption-safe system-memory encode async_depth=1");
    }

#ifdef _WIN32
    // Intel's legacy Haswell Media SDK driver can accept the QSV preflight but
    // fail a sustained 1080i encode with MFX_ERR_DEVICE_FAILED when FFmpeg's
    // default asynchronous surface queue fills. A depth of one completed the
    // same three-minute MPEG-2/AC-3 workload that otherwise failed within
    // seconds. Keep this Windows-only and configurable so newer adapters can
    // opt back into a deeper queue after physical validation.
    if(backend=="qsv") {
        const auto depth=ini.get_ll("hardware","windows_qsv_async_depth",1);
        if(depth>0) set_output_opt(a,{"-async_depth"},"-async_depth",std::to_string(depth));
    }
#endif

    if(lower(ini.get("video","gop_mode","clamp"))=="clamp") {
        auto g=get_opt_value(a,{"-g"}); long long maxg=ini.get_ll("video","gop_max",60);
        if(g && maxg>0 && parse_ll(*g,maxg)>maxg) set_output_opt(a,{"-g"},"-g",std::to_string(maxg));
    }
    if(lower(ini.get("video","bframes_mode","override"))=="override") set_output_opt(a,{"-bf"},"-bf",ini.get("video","bframes","0"));

    auto preset=ini.get("video","preset","auto"); if(preset=="auto") preset=ini.get("video","preset_"+backend,"");
    if(lower(ini.get("video","preset_mode","override"))=="override" && !preset.empty()) {
        if(p.name=="windows-x64" && backend=="amf") {
            // AMF calls its speed/balanced/quality option quality, not preset.
            remove_opt_value(a,{"-preset"});
            set_output_opt(a,{"-quality"},"-quality",preset);
        } else set_output_opt(a,{"-preset"},"-preset",preset);
    }

    auto br=get_opt_value(a,{"-b:v","-b"});
    if(br) {
        set_output_opt(a,{"-b:v","-b"},"-b:v",*br);
    }
    if(br) if(auto bps=parse_bitrate_bps(*br)) {
        double mm=1.5,bm=3.0; try{mm=std::stod(ini.get("video","maxrate_multiplier","1.5"));}catch(...){} try{bm=std::stod(ini.get("video","bufsize_multiplier","3.0"));}catch(...){}
        set_output_opt(a,{"-maxrate","-maxrate:v"},"-maxrate",format_bitrate((long long)(*bps*mm)));
        set_output_opt(a,{"-bufsize","-bufsize:v"},"-bufsize",format_bitrate((long long)(*bps*bm)));
        if(runtime_rate_requested&&stdinctrl&&runtime_rate_encoder_qualified(p.name,codec,has_flag(a,"-sagetvamfratectrl"),get_output_opt_value(a,{"-sagetv_runtime_rate"})=="1")
           &&ini.get_bool("stdinctrl","runtime_bitrate_control",false)) {
            // Match the externally qualified CBR/no-B-frame profile. Keep VBV
            // fixed across changes; no resolution/frame-rate or decoder reset.
            set_output_opt(a,{"-maxrate","-maxrate:v"},"-maxrate",*br);
            set_output_opt(a,{"-bufsize","-bufsize:v"},"-bufsize",*br);
            set_output_opt(a,{"-bf"},"-bf","0");
            if(codec=="h264_nvenc") {
                set_output_opt(a,{"-rc"},"-rc","cbr");
                set_output_opt(a,{"-rc-lookahead"},"-rc-lookahead","0");
                set_output_opt(a,{"-zerolatency"},"-zerolatency","1");
            } else if(codec=="h264_amf") {
                set_output_opt(a,{"-rc"},"-rc","cbr");
                set_output_opt(a,{"-usage"},"-usage","lowlatency");
                set_output_opt(a,{"-quality"},"-quality","speed");
                set_output_opt(a,{"-forced_idr"},"-forced_idr","1");
            } else if(codec=="h264_vaapi") {
                set_output_opt(a,{"-rc_mode"},"-rc_mode","CBR");
                set_output_opt(a,{"-refs"},"-refs","1");
            } else {
            set_output_opt(a,{"-look_ahead"},"-look_ahead","0");
            set_output_opt(a,{"-async_depth"},"-async_depth","1");
            set_output_opt(a,{"-bitrate_limit"},"-bitrate_limit","0");
            }
        }
        else if(completed_eof_direct_captions && codec=="h264_vaapi") {
            // Match the stable CBR VAAPI encoder profile also when the user
            // leaves in-place adjustment disabled. The original-video tap
            // still owns captions; fixed-rate playback must not depend on
            // the runtime-rate opt-in to avoid Mesa's default RC path.
            set_output_opt(a,{"-rc_mode"},"-rc_mode","CBR");
            set_output_opt(a,{"-maxrate","-maxrate:v"},"-maxrate",*br);
            set_output_opt(a,{"-bufsize","-bufsize:v"},"-bufsize",*br);
            set_output_opt(a,{"-bf"},"-bf","0");
            set_output_opt(a,{"-refs"},"-refs","1");
        }
        else if(direct_stream&&p.name=="linux-x64"&&codec=="h264_qsv"&&input
                &&input->string()!="-"&&input->string().rfind("pipe:",0)!=0) {
            // Only the plugin-owned file producer: preserve stock/legacy,
            // Copy, raw DVD and other encoders. CBR bounds replace the SDK's
            // implicit minimum, not the user's resolution, FPS or budget.
            set_output_opt(a,{"-maxrate","-maxrate:v"},"-maxrate",*br);
            set_output_opt(a,{"-bufsize","-bufsize:v"},"-bufsize",format_bitrate(*bps*2));
            set_output_opt(a,{"-bf"},"-bf","0");
            set_output_opt(a,{"-look_ahead"},"-look_ahead","0");
            set_output_opt(a,{"-async_depth"},"-async_depth","1");
            set_output_opt(a,{"-bitrate_limit"},"-bitrate_limit","0");
            log.log("owned QSV bounded bitrate requested=",*bps,"; SDK bitrate floor disabled");
        }
    }

    // MiniPlayer fixed-push profiles are a wire contract, not merely a codec hint.
    // If SageTV explicitly supplied an audio codec/shape or output container, keep it
    // by default and change only the requested video encoder family.  v0.4.1 broke
    // this contract by converting Matroska+MP2 to MPEG-TS+AC3-copy, which produced
    // audio-only playback on the tested MiniPlayer and was followed by a native
    // SageTV abort while switching files.
    const bool preserve_contract = sagetv_job && ini.get_bool("compatibility","preserve_sagetv_output_contract",true);
    const auto requested_audio = get_opt_value(original,{"-acodec","-c:a","-codec:a"});
    const auto requested_output_format = get_opt_value(original,{"-f"});

    if(preserve_contract && requested_audio) {
        // SageTV's legacy FFmpeg adapter still translates AAC to libfaac. Modern
        // FFmpeg removed that external encoder years ago and provides the native
        // encoder as "aac". Preserve the requested AAC wire codec while translating
        // only the obsolete encoder implementation name.
        if(ieq(*requested_audio,"libfaac")) {
            set_output_opt(a,{"-acodec","-c:a","-codec:a"},"-c:a","aac");
            log.log("compat: translated obsolete SageTV audio encoder libfaac to aac");
        } else {
            log.log("compat: preserving SageTV requested audio contract codec=",*requested_audio);
        }
    } else {
        auto amode=lower(ini.get("audio","mode","copy"));
        if(amode=="copy") {
            remove_opt_value(a,{"-ab","-b:a"});
            remove_opt_value(a,{"-ar"});
            remove_opt_value(a,{"-ac"});
            set_output_opt(a,{"-acodec","-c:a","-codec:a"},"-c:a","copy");
        }
        else if(amode=="ac3") set_output_opt(a,{"-acodec","-c:a","-codec:a"},"-c:a",ini.get("audio","codec","ac3"));
    }

    if(preserve_contract && requested_output_format) {
        log.log("compat: preserving SageTV requested output container=",*requested_output_format);
    } else if(lower(ini.get("output","format_mode","override"))=="override") {
        set_output_opt(a,{"-f"},"-f",ini.get("output","format","mpegts"));
    }

    // Generic low-latency options are safe for the requested muxer.
    if(lower(ini.get("output","flush_packets_mode","override"))=="override") set_output_opt(a,{"-flush_packets"},"-flush_packets",ini.get("output","flush_packets","1"));
    if(lower(ini.get("output","max_interleave_delta_mode","override"))=="override") set_output_opt(a,{"-max_interleave_delta"},"-max_interleave_delta",ini.get("output","max_interleave_delta","500000"));

    // MPEG-TS-specific options must never be injected into Matroska/other fixed-push
    // formats.  Determine the final output muxer after the compatibility decision.
    auto effective_format=get_output_opt_value(a,{"-f"});
    const bool output_is_mpegts=effective_format && ieq(*effective_format,"mpegts");
    if(output_is_mpegts) {
        // Stock SageTV's Fixed MiniPlayer command always supplies -sn and maps
        // only its chosen video/audio streams. That is correct for the old
        // transcoder, but it silently removes DVB bitmap and DVB Teletext
        // subtitle PIDs before a modern Android client can discover or decode
        // them. Preserve every recognized subtitle stream only for a mapped
        // MPEG-TS-to-MPEG-TS SageTV transcode. Optional mapping keeps ordinary
        // ATSC recordings (which have no subtitle stream) valid, while stream
        // copy retains the original DVB codec and language descriptors.
        const bool preserve_broadcast_subtitles=
            ini.get_bool("closed_captions","preserve_mpegts_subtitles",true);
        if(preserve_broadcast_subtitles && sagetv_job && input &&
           likely_mpegts(*input)) {
            remove_flag(a,"-sn");
            // Adding the FIRST -map disables FFmpeg's automatic A/V stream
            // selection. Stock Core can omit all maps when its old metadata
            // parser cannot describe this source: a subtitle-only map then
            // produces a tiny TS with no playable video/audio. Retain automatic
            // A/V (and the first compatible subtitle via -c:s copy) in that
            // case. Only extend an existing explicit selection, never guess
            // first-video/first-audio and change stock's selection semantics.
            if(get_output_opt_value(a,{"-map"}))
                add_output_tokens(a,{"-map","0:s?"});
            set_output_opt(a,{"-scodec","-c:s","-codec:s"},"-c:s","copy");
            log.log("compat: preserved MPEG-TS DVB/Teletext subtitle streams");
        }
        if(lower(ini.get("output","muxpreload_mode","override"))=="override") set_output_opt(a,{"-muxpreload"},"-muxpreload",ini.get("output","muxpreload","0"));
        if(lower(ini.get("output","muxdelay_mode","override"))=="override") set_output_opt(a,{"-muxdelay"},"-muxdelay",ini.get("output","muxdelay","0"));
        if(ini.get_bool("output","mpegts_initial_discontinuity",true)) {
            auto mf=get_opt_value(a,{"-mpegts_flags"}); auto v=mf.value_or(""); if(v.find("initial_discontinuity")==std::string::npos) v += "+initial_discontinuity";
            if(ini.get_bool("output","mpegts_resend_headers",true) && v.find("resend_headers")==std::string::npos) v += "+resend_headers";
            set_output_opt(a,{"-mpegts_flags"},"-mpegts_flags",v);
        }
    } else {
        remove_opt_value(a,{"-mpegts_flags"});
        remove_opt_value(a,{"-muxpreload"});
        remove_opt_value(a,{"-muxdelay"});
    }

    // Preserve A/53 CEA-608/708 caption side data where common H.264 encoders expose -a53cc.
    if(in_band_caption_required && (backend=="qsv"||backend=="nvenc"||backend=="vaapi"||backend=="software"))
        set_output_opt(a,{"-a53cc"},"-a53cc","1");
    else if(completed_eof_direct_captions)
        remove_opt_value(a,{"-a53cc"});

    // SageTV live recordings with a .ts/.m2ts suffix are known MPEG-TS. Tell
    // libavformat directly so it does not spend startup time identifying the
    // container again. Insert this last: -f is both an input and output option,
    // and earlier output-option normalization must continue to see the actual
    // MiniPlayer output muxer rather than this input demuxer hint.
    if(active && input && likely_mpegts(*input) && ini.get_bool("active_file","force_mpegts_demuxer",true)) {
        auto p=input_option_pos(a);
        a.insert(a.begin()+p,{"-f","mpegts"});
        log.log("compat: active-file input demuxer forced to mpegts");
    }

    auto extra=trim(ini.get("video","extra_"+backend,""));
    if(!extra.empty()) log.log("NOTE extra_",backend," is configured but shell-style token parsing is intentionally disabled in v0.1 for safety: ",extra);

    return a;
}

struct ControlConfig {
    bool enabled=true, case_insensitive=true, rate_enabled=false;
    std::set<std::string> stop;
    std::string rate_mode="forward";
    std::string inactive_action="terminate_child";
    bool active=false;
    bool isolate_child_process=true;
    long long terminate_grace_ms=2000;
    // Explicitly negotiated disposable completed-file Push output only.
    // Parent abandonment must not spend seconds draining obsolete GPU frames.
    bool fast_parent_stop=false;
    // A qualified WSL/D3D12 VAAPI session can begin at a safe rate and
    // increase the SAME encoder after the first completed HLS segment.
    fs::path warmup_playlist;
    int warmup_initial_kbps=0;
    int warmup_target_kbps=0;
};

#include "push_rate_bridge.h"

static bool is_stop_cmd(const ControlConfig& c, std::string line) {
    line=trim(line); if(c.case_insensitive) line=lower(line); return c.stop.count(line)>0;
}
static bool starts_ci(const std::string& s, const std::string& p) { return lower(trim(s)).rfind(lower(p),0)==0; }

static bool contains_hardware_runtime_failure(const std::string& text) {
    const auto diagnostic=lower(text);
    return diagnostic.find("device failed")!=std::string::npos ||
           diagnostic.find("mfx_err_device_failed")!=std::string::npos ||
           diagnostic.find("device lost")!=std::string::npos ||
           diagnostic.find("gpu hang")!=std::string::npos;
}

#ifndef _WIN32
static volatile sig_atomic_t g_mim_parent_signal = 0;
static void mim_parent_signal_handler(int sig) { g_mim_parent_signal = sig; }

static int run_child_posix(const fs::path& exe, const std::vector<std::string>& args,
                           const ControlConfig& cc, Logger& log, bool log_stderr,
                           bool legacy_metadata_output,
                           bool& hardware_runtime_failure, PushRateBridge* push=nullptr) {
    const auto child_phase_start=std::chrono::steady_clock::now();
    bool input_header_seen=false,output_header_seen=false;
    std::error_code warmup_error;
    const bool warmup_preexisting=!cc.warmup_playlist.empty()&&fs::exists(cc.warmup_playlist,warmup_error)&&!warmup_error;
    const auto warmup_initial_write=warmup_preexisting
        ?fs::last_write_time(cc.warmup_playlist,warmup_error):fs::file_time_type{};
    bool warmup_sent=false;
    // The MIM must survive a child closing its stdin or SageTV closing an
    // inherited pipe.  Restore normal SIGPIPE semantics in ffmpeg.real after
    // fork so a broken MiniPlayer output pipe terminates FFmpeg, not the MIM.
    struct sigaction old_sigpipe{};
    struct sigaction ign_sigpipe{};
    ign_sigpipe.sa_handler=SIG_IGN;
    sigemptyset(&ign_sigpipe.sa_mask);
    sigaction(SIGPIPE,&ign_sigpipe,&old_sigpipe);

    int pin[2];
    if(pipe(pin)!=0){ log.log("ERROR stdin pipe failed errno=",errno); sigaction(SIGPIPE,&old_sigpipe,nullptr); return 127; }
    // Raw media and child diagnostics share this poll loop. A blocking write
    // here can prevent draining stderr while FFmpeg waits for stderr space.
    // Control mode keeps its existing command-forwarding semantics.
    if(!cc.enabled) {
        int flags=fcntl(pin[1],F_GETFL,0);
        if(flags<0 || fcntl(pin[1],F_SETFL,flags|O_NONBLOCK)<0) {
            log.log("ERROR raw stdin nonblocking setup failed errno=",errno);
            close(pin[0]);close(pin[1]);sigaction(SIGPIPE,&old_sigpipe,nullptr);return 127;
        }
    }

    int perr[2]={-1,-1};
    bool capture_stderr=log_stderr || legacy_metadata_output;
    if(capture_stderr && pipe(perr)!=0) {
        if(legacy_metadata_output) {
            log.log("ERROR metadata stderr adapter pipe failed errno=",errno);
            close(pin[0]); close(pin[1]);
            sigaction(SIGPIPE,&old_sigpipe,nullptr);
            return 127;
        }
        log.log("WARNING stderr capture pipe failed errno=",errno,"; inheriting stderr");
        log_stderr=false;
        capture_stderr=false;
    }

    // Record the MIM PID before fork. On Linux, ffmpeg.real arms a parent-death
    // SIGKILL before exec so a hard-killed/destroyed MIM cannot leave the old
    // hardware transcoder running across a SageTV MiniPlayer full switch.
    const pid_t mim_parent_pid=getpid();
    pid_t pid=fork();
    if(pid<0){
        close(pin[0]); close(pin[1]);
        if(perr[0]>=0) close(perr[0]);
        if(perr[1]>=0) close(perr[1]);
        sigaction(SIGPIPE,&old_sigpipe,nullptr);
        return 127;
    }
    if(pid==0){
        // Put ffmpeg.real in its own process group before exec.  STOP/QUIT can
        // then target only FFmpeg and any helper descendants; the SageTV JVM
        // and the MIM remain outside this group.
        if(cc.isolate_child_process) (void)setpgid(0,0);
#ifdef __linux__
        if(cc.isolate_child_process) {
            // PR_SET_PDEATHSIG survives exec. If SageTV destroys the MIM with a
            // signal instead of sending STOP/QUIT, the direct ffmpeg.real child
            // is still guaranteed to receive SIGKILL. Check getppid() afterward
            // to close the small race where the parent died before prctl().
            if(prctl(PR_SET_PDEATHSIG,SIGKILL)!=0) _exit(125);
            if(getppid()!=mim_parent_pid) _exit(125);
        }
#endif
        struct sigaction dfl_sigpipe{};
        dfl_sigpipe.sa_handler=SIG_DFL;
        sigemptyset(&dfl_sigpipe.sa_mask);
        sigaction(SIGPIPE,&dfl_sigpipe,nullptr);

        dup2(pin[0],STDIN_FILENO);
        close(pin[0]); close(pin[1]);
        if(capture_stderr) {
            close(perr[0]);
            dup2(perr[1],STDERR_FILENO);
            close(perr[1]);
        }
        std::vector<char*> av; std::string ex=exe.string(); av.push_back(ex.data());
        std::vector<std::string> copy=args; for(auto& x:copy) av.push_back(x.data()); av.push_back(nullptr);
        execv(ex.c_str(),av.data()); _exit(127);
    }

    // Race-proof the child's process-group creation from the parent too. EACCES
    // simply means the child already exec'd after successfully doing setpgid().
    if(cc.isolate_child_process && setpgid(pid,pid)!=0 && errno!=EACCES && errno!=ESRCH)
        log.log("WARNING child process-group isolation setpgid failed pid=",pid," errno=",errno);
    else if(cc.isolate_child_process) {
        log.log("safety: ffmpeg child isolated pid=",pid," pgid=",pid);
#ifdef __linux__
        log.log("safety: parent-death SIGKILL configured for ffmpeg child pid=",pid," mim_pid=",mim_parent_pid);
#endif
    }

    // SageTV may destroy the MIM process directly while performing a full
    // MiniPlayer encoding switch. Convert normal termination signals into a
    // child-process-group teardown so ffmpeg.real is reaped before MIM exits.
    g_mim_parent_signal=0;
    struct sigaction parent_sa{}, old_sigterm{}, old_sigint{}, old_sighup{}, old_sigquit{};
    parent_sa.sa_handler=mim_parent_signal_handler;
    sigemptyset(&parent_sa.sa_mask);
    sigaction(SIGTERM,&parent_sa,&old_sigterm);
    sigaction(SIGINT,&parent_sa,&old_sigint);
    sigaction(SIGHUP,&parent_sa,&old_sighup);
    sigaction(SIGQUIT,&parent_sa,&old_sigquit);

    close(pin[0]);
    if(capture_stderr) {
        close(perr[1]);
        fcntl(perr[0],F_SETFL,fcntl(perr[0],F_GETFL,0)|O_NONBLOCK);
    }
    fcntl(STDIN_FILENO,F_SETFL,fcntl(STDIN_FILENO,F_GETFL,0)|O_NONBLOCK);

    std::string buf, errbuf, metadata_pending, raw_pending;
    constexpr size_t raw_pending_limit=64*1024;
    bool stdin_open=true, child_stdin_open=true, kill_escalated=false, parent_signal_logged=false;
    int status=0;
    std::optional<std::chrono::steady_clock::time_point> terminate_requested;

    auto signal_child=[&](int sig,const char* reason){
        if(cc.isolate_child_process) {
            if(kill(-pid,sig)==0) {
                log.log("control: ",reason," -> signal=",sig," ffmpeg process-group pgid=",pid);
                return;
            }
            int group_errno=errno;
            if(group_errno==ESRCH) return;
            if(kill(pid,sig)!=0 && errno!=ESRCH) {
                log.log("WARNING safety: failed to signal child pid=",pid," sig=",sig," group_errno=",group_errno," errno=",errno);
                return;
            }
            log.log("control: ",reason," -> signal=",sig," ffmpeg child pid=",pid," (process-group signal failed errno=",group_errno,")");
            return;
        }
        if(kill(pid,sig)!=0 && errno!=ESRCH) {
            log.log("WARNING safety: failed to signal child pid=",pid," sig=",sig," errno=",errno);
            return;
        }
        log.log("control: ",reason," -> signal=",sig," ffmpeg child pid=",pid);
    };
    auto request_terminate=[&](const char* reason,bool abandoned=false){
        if(!terminate_requested) {
            terminate_requested=std::chrono::steady_clock::now();
            if(abandoned && cc.fast_parent_stop) {
                kill_escalated=true;
                signal_child(SIGKILL,"negotiated obsolete Push output");
            } else signal_child(SIGTERM,reason);
        }
    };
    auto handle_parent_stdin_closed=[&](const char* reason){
        if(!stdin_open) return;
        stdin_open=false;
        // SageTV's MiniPlayer full-switch path can close the transcoder stdin
        // without first writing STOP/QUIT. For -stdinctrl jobs, EOF/HUP is an
        // unambiguous teardown event and must terminate the isolated FFmpeg
        // process group before the next MiniPlayer is initialized.
        if(cc.enabled) {
            log.log("control: ",reason," -> terminate ffmpeg process-group");
            request_terminate(reason,true);
        }
        // Raw EOF must follow every queued byte, not just the parent's EOF.
        if(child_stdin_open && pin[1]>=0 && (cc.enabled || raw_pending.empty())) {
            close(pin[1]); pin[1]=-1; child_stdin_open=false;
        }
    };
    auto send_line=[&](const std::string& l){
        if(!child_stdin_open) return;
        std::string x=l+"\n";
        ssize_t n=write(pin[1],x.data(),x.size());
        if(n<0 && (errno==EPIPE || errno==EBADF)) {
            log.log("safety: ffmpeg stdin closed while forwarding control; containing EPIPE");
            close(pin[1]); pin[1]=-1; child_stdin_open=false;
        } else if(n<0) {
            log.log("WARNING control write to ffmpeg stdin failed errno=",errno);
        }
    };
    auto log_err_lines=[&](){
        size_t e;
        while((e=errbuf.find_first_of("\r\n"))!=std::string::npos) {
            auto line=errbuf.substr(0,e);
            size_t skip=1;
            if(e+1<errbuf.size() && errbuf[e]=='\r' && errbuf[e+1]=='\n') skip=2;
            errbuf.erase(0,e+skip);
            // Bounded observations of existing stderr, not stdout interception,
            // first-packet claims, polling or extra encoder/probe work.
            if((cc.enabled || legacy_metadata_output) &&
               ((!input_header_seen && line.find("Input #0,")!=std::string::npos) ||
                (!output_header_seen && line.find("Output #0,")!=std::string::npos))) {
                const bool input_header=line.find("Input #0,")!=std::string::npos;
                if(input_header)input_header_seen=true;else output_header_seen=true;
                log.log("startup-phase pid=",mim_parent_pid," phase=",
                    input_header?"input_header_observed":"output_header_observed",
                    " child_elapsed_ms=",std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now()-child_phase_start).count());
            }
            if(!line.empty()) log.log("ffmpeg-stderr: ",line);
        }
    };
    auto drain_stderr=[&](){
        if(!capture_stderr) return;
        char tmp[4096];
        for(;;) {
            ssize_t n=read(perr[0],tmp,sizeof(tmp));
            if(n>0) {
                if(push)push->observe(std::string(tmp,(size_t)n));
                if(contains_hardware_runtime_failure(std::string(tmp,(size_t)n)))
                    hardware_runtime_failure=true;
                // Preserve normal child stderr exactly. Metadata probes alone
                // receive the legacy stream-index delimiter SageTV parses.
                std::string forwarded=legacy_metadata_output
                    ? adapt_sagetv_metadata_chunk(metadata_pending,tmp,(size_t)n)
                    : std::string(tmp,(size_t)n);
                ssize_t off=0;
                while(off<(ssize_t)forwarded.size()) {
                    ssize_t w=write(STDERR_FILENO,forwarded.data()+off,forwarded.size()-(size_t)off);
                    if(w<=0) break;
                    off+=w;
                }
                if(log_stderr) {
                    errbuf.append(forwarded);
                    log_err_lines();
                }
                continue;
            }
            break;
        }
    };

    for(;;){
        struct pollfd pfds[3]; nfds_t nfds=0; int stdin_idx=-1, err_idx=-1;
        if(stdin_open && (cc.enabled || raw_pending.size()<raw_pending_limit)) { stdin_idx=(int)nfds; pfds[nfds++]={STDIN_FILENO,POLLIN|POLLHUP,0}; }
        if(capture_stderr) { err_idx=(int)nfds; pfds[nfds++]={perr[0],POLLIN|POLLHUP,0}; }
        if(!cc.enabled && child_stdin_open && !raw_pending.empty()) pfds[nfds++]={pin[1],POLLOUT|POLLHUP,0};
        int pr=poll(pfds,nfds,100);
        if(pr>0 && stdin_idx>=0) {
            auto re=pfds[stdin_idx].revents;
            // A closed writer can leave POLLIN|POLLHUP while more than one
            // chunk is still buffered. HUP is not EOF: drain until read()==0
            // before closing the child's pipe, or tiny DVD cells lose their
            // trailing video/PES data. A HUP-only read cannot block on a live
            // writer; existing control EOF teardown remains on the real EOF.
            if(re&(POLLIN|POLLHUP)) {
                char tmp[1024]; ssize_t n=read(STDIN_FILENO,tmp,sizeof(tmp));
                if(n>0){
                    if(!cc.enabled) {
                        if(child_stdin_open) raw_pending.append(tmp,(size_t)n);
                    } else {
                        buf.append(tmp,(size_t)n); size_t e;
                        while((e=buf.find_first_of("\r\n"))!=std::string::npos){
                            auto line=buf.substr(0,e); size_t skip=1;
                            if(e+1<buf.size() && buf[e]=='\r'&&buf[e+1]=='\n')skip=2;
                            buf.erase(0,e+skip);
                            auto t=trim(line); if(t.empty()) continue; log.log("stdin: ",t);
                            if(is_stop_cmd(cc,t)) request_terminate("stop");
                            else if(starts_ci(t,"inactivefile")){
                                if(cc.active && cc.inactive_action=="terminate_child") request_terminate("inactivefile");
                                else log.log("control: inactivefile consumed action=",cc.inactive_action);
                            }
                            else if(starts_ci(t,"videorateadapt")||starts_ci(t,"sagetv_videorateadapt")){
                                if(!cc.rate_enabled) log.log("control: videorateadapt consumed (stream-copy/no rate-control encoder)");
                                else if(cc.rate_mode=="forward") send_line(t);
                                else log.log("control: videorateadapt ignored mode=",cc.rate_mode);
                            }
                            else send_line(t);
                        }
                    }
                } else if(n==0) handle_parent_stdin_closed("stdin EOF");
            }
        }
        if(pr>0 && err_idx>=0 && (pfds[err_idx].revents&(POLLIN|POLLHUP))) drain_stderr();
        if(!cc.enabled && child_stdin_open && !raw_pending.empty()) {
            ssize_t written=write(pin[1],raw_pending.data(),raw_pending.size());
            if(written>0) raw_pending.erase(0,(size_t)written);
            else if(written<0 && errno!=EINTR && errno!=EAGAIN && errno!=EWOULDBLOCK) {
                log.log("WARNING raw media write to ffmpeg stdin failed errno=",errno);
                close(pin[1]);pin[1]=-1;child_stdin_open=false;raw_pending.clear();
            }
        }
        if(!cc.enabled && !stdin_open && child_stdin_open && raw_pending.empty()) {
            close(pin[1]);pin[1]=-1;child_stdin_open=false;
        }

        if(push && !terminate_requested && child_stdin_open) {
            const auto command=push->poll();
            if(!command.empty())send_line(command);
        }
        if(!warmup_sent && !terminate_requested && child_stdin_open && cc.warmup_target_kbps>cc.warmup_initial_kbps) {
            std::error_code ec;
            const bool exists=fs::exists(cc.warmup_playlist,ec)&&!ec;
            const bool fresh=exists&&(!warmup_preexisting ||
                fs::last_write_time(cc.warmup_playlist,ec)!=warmup_initial_write)&&!ec;
            if(fresh) {
                std::ifstream playlist(cc.warmup_playlist,std::ios::binary);
                std::string header(4096,'\0');
                playlist.read(header.data(),(std::streamsize)header.size());
                header.resize((size_t)playlist.gcount());
                if(header.find("#EXTINF:")!=std::string::npos) {
                    const int delta=cc.warmup_target_kbps-cc.warmup_initial_kbps;
                    send_line("videorateadapt +"+std::to_string(delta));
                    warmup_sent=true;
                    log.log("compat: WSL VAAPI warm-start first segment complete; requested same-encoder target_kbps=",
                            cc.warmup_target_kbps," initial_kbps=",cc.warmup_initial_kbps);
                }
            }
        }
        if(g_mim_parent_signal!=0 && !parent_signal_logged) {
            parent_signal_logged=true;
            const int sig=(int)g_mim_parent_signal;
            log.log("control: parent signal=",sig," -> terminate ffmpeg process-group");
            request_terminate("parent signal",true);
            // Do not accept further SageTV control bytes after process teardown
            // has begun. Closing this write end also guarantees FFmpeg sees EOF.
            stdin_open=false;
            if(child_stdin_open && pin[1]>=0) {
                close(pin[1]); pin[1]=-1; child_stdin_open=false;
            }
        }

        if(terminate_requested && !kill_escalated && cc.terminate_grace_ms>=0) {
            auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-*terminate_requested).count();
            if(elapsed>=cc.terminate_grace_ms) {
                kill_escalated=true;
                signal_child(SIGKILL,"terminate grace expired");
            }
        }

        pid_t r=waitpid(pid,&status,WNOHANG);
        if(r==pid) {
            // Drain bytes written immediately before exit before closing the pipe.
            for(int i=0;i<4;++i) { drain_stderr(); usleep(1000); }
            break;
        }
    }
    if(child_stdin_open && pin[1]>=0) close(pin[1]);
    if(capture_stderr) {
        drain_stderr();
        if(legacy_metadata_output) {
            auto tail=adapt_sagetv_metadata_chunk(metadata_pending,nullptr,0,true);
            if(!tail.empty()) {
                ssize_t off=0;
                while(off<(ssize_t)tail.size()) {
                    ssize_t w=write(STDERR_FILENO,tail.data()+off,tail.size()-(size_t)off);
                    if(w<=0) break;
                    off+=w;
                }
                if(log_stderr) errbuf.append(tail);
            }
        }
        close(perr[0]);
        if(log_stderr && !errbuf.empty()) log.log("ffmpeg-stderr: ",errbuf);
    }
    sigaction(SIGTERM,&old_sigterm,nullptr);
    sigaction(SIGINT,&old_sigint,nullptr);
    sigaction(SIGHUP,&old_sighup,nullptr);
    sigaction(SIGQUIT,&old_sigquit,nullptr);
    sigaction(SIGPIPE,&old_sigpipe,nullptr);
    g_mim_parent_signal=0;
    if(WIFEXITED(status)) return WEXITSTATUS(status);
    if(WIFSIGNALED(status)) {
        int sig=WTERMSIG(status);
        log.log("safety: ffmpeg child terminated by signal=",sig,"; parent SageTV/MIM remain isolated");
        return 128+sig;
    }
    return 1;
}
#else
static std::wstring widen(const std::string& s){
    if(s.empty())return{};
    int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
    if(n<=1)return{};
    std::wstring w((size_t)n,L'\0');
    MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,w.data(),n);
    w.resize((size_t)n-1);
    return w;
}
static std::wstring quote_win(const std::wstring& s){ if(s.find_first_of(L" \t\"")==std::wstring::npos)return s; std::wstring r=L"\""; unsigned bs=0; for(wchar_t c:s){ if(c==L'\\'){bs++;continue;} if(c==L'\"'){r.append(bs*2+1,L'\\');r+=L'\"';bs=0;continue;} r.append(bs,L'\\');bs=0;r+=c;} r.append(bs*2,L'\\');r+=L'\"'; return r; }
static DWORD windows_priority_class(const std::vector<std::string>& original){
    auto value=get_opt_value(original,{"-priority"});
    if(!value) return 0;
    const auto requested=lower(trim(*value));
    if(requested=="idle") return IDLE_PRIORITY_CLASS;
    if(requested=="belownormal" || requested=="below_normal") return BELOW_NORMAL_PRIORITY_CLASS;
    if(requested=="normal") return NORMAL_PRIORITY_CLASS;
    if(requested=="abovenormal" || requested=="above_normal") return ABOVE_NORMAL_PRIORITY_CLASS;
    if(requested=="high") return HIGH_PRIORITY_CLASS;
    // Never grant REALTIME_PRIORITY_CLASS from a media command. An unknown or
    // unsafe value safely falls back to the inherited process priority.
    return 0;
}
static int run_child_windows(const fs::path& exe,const std::vector<std::string>& args,
                             const ControlConfig& cc,Logger& log,
                             bool legacy_metadata_output,
                             bool log_stderr,
                             DWORD priority_class,
                             bool& hardware_runtime_failure,PushRateBridge* push=nullptr){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    HANDLE rd=nullptr,wr=nullptr;
    if(!CreatePipe(&rd,&wr,&sa,0))return 127;
    SetHandleInformation(wr,HANDLE_FLAG_INHERIT,0);

    std::wstring cmd=quote_win(exe.wstring());
    for(auto&a:args)cmd+=L" "+quote_win(widen(a));
    std::vector<wchar_t> mutable_cmd(cmd.begin(),cmd.end()); mutable_cmd.push_back(0);
    HANDLE err_rd=nullptr,err_wr=nullptr;
    const bool capture_stderr=legacy_metadata_output || log_stderr || push!=nullptr;
    if(capture_stderr) {
        if(!CreatePipe(&err_rd,&err_wr,&sa,0)) {
            CloseHandle(rd); CloseHandle(wr); return 127;
        }
        SetHandleInformation(err_rd,HANDLE_FLAG_INHERIT,0);
    }
    STARTUPINFOW si{}; si.cb=sizeof(si); si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=rd; si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError=capture_stderr?err_wr:GetStdHandle(STD_ERROR_HANDLE);

    // SageTV implements a Fixed-mode seek by destroying the current transcoder
    // process and immediately launching a replacement with a new -ss value.
    // On Windows, terminating this MIM wrapper does not normally terminate the
    // independently-created ffmpeg.real child. The orphan can keep SageTV's old
    // stdout pipe and the QSV/NVENC session alive long enough for the replacement
    // encoder to fail, producing a Broken-pipe/Invalid-argument restart loop.
    //
    // Put the child in a private kill-on-close Job Object before it can execute.
    // If SageTV destroys the wrapper, Windows closes the wrapper's job handle and
    // atomically terminates the complete child process tree. A platform/policy
    // that refuses Job assignment falls back to the historical launch behavior
    // and is logged; playback must never fail merely because containment was
    // unavailable.
    HANDLE child_job=CreateJobObjectW(nullptr,nullptr);
    bool kill_on_close=false;
    if(child_job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION job_info{};
        job_info.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(SetInformationJobObject(child_job,JobObjectExtendedLimitInformation,
                                   &job_info,sizeof(job_info))) {
            kill_on_close=true;
        } else {
            log.log("WARNING SetInformationJobObject(KILL_ON_JOB_CLOSE) failed code=",GetLastError());
            CloseHandle(child_job); child_job=nullptr;
        }
    } else {
        log.log("WARNING CreateJobObject failed code=",GetLastError());
    }

    PROCESS_INFORMATION pi{};
    const DWORD creation_flags=priority_class | (kill_on_close?CREATE_SUSPENDED:0);
    BOOL ok=CreateProcessW(exe.wstring().c_str(),mutable_cmd.data(),nullptr,nullptr,TRUE,
                           creation_flags,nullptr,exe.parent_path().wstring().c_str(),&si,&pi);
    CloseHandle(rd);
    if(err_wr) CloseHandle(err_wr);
    if(!ok){
        const DWORD error=GetLastError();
        if(child_job) CloseHandle(child_job);
        CloseHandle(wr);if(err_rd)CloseHandle(err_rd);
        log.log("ERROR CreateProcess failed code=",error);return 127;
    }
    if(kill_on_close) {
        if(AssignProcessToJobObject(child_job,pi.hProcess)) {
            log.log("lifecycle: child assigned to Windows kill-on-close job pid=",pi.dwProcessId);
        } else {
            const DWORD error=GetLastError();
            log.log("WARNING AssignProcessToJobObject failed code=",error,
                    "; continuing without child containment");
            CloseHandle(child_job); child_job=nullptr; kill_on_close=false;
        }
        ResumeThread(pi.hThread);
    }
    if(push && !kill_on_close) {
        // Negotiated mailbox custody cannot outlive an uncontained child.
        // Preserve ordinary legacy fallback, but refuse this optional owner.
        TerminateProcess(pi.hProcess,78);WaitForSingleObject(pi.hProcess,2000);
        if(err_rd)CloseHandle(err_rd);CloseHandle(wr);
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return 78;
    }

    std::mutex push_mutex;
    std::thread metadata_thread;
    if(capture_stderr) {
        metadata_thread=std::thread([err_rd,&log,legacy_metadata_output,log_stderr,
                                     &hardware_runtime_failure,push,&push_mutex](){
            std::string pending;
            char tmp[4096]; DWORD n=0;
            HANDLE parent_stderr=GetStdHandle(STD_ERROR_HANDLE);
            while(ReadFile(err_rd,tmp,(DWORD)sizeof(tmp),&n,nullptr) && n>0) {
                if(push){std::lock_guard<std::mutex> guard(push_mutex);push->observe(std::string(tmp,(size_t)n));}
                if(contains_hardware_runtime_failure(std::string(tmp,(size_t)n)))
                    hardware_runtime_failure=true;
                auto forwarded=legacy_metadata_output
                    ? adapt_sagetv_metadata_chunk(pending,tmp,(size_t)n)
                    : std::string(tmp,(size_t)n);
                if(!forwarded.empty()) {
                    DWORD off=0;
                    while(parent_stderr!=INVALID_HANDLE_VALUE && parent_stderr!=nullptr
                            && off<forwarded.size()) {
                        DWORD written=0;
                        if(!WriteFile(parent_stderr,forwarded.data()+off,
                                      (DWORD)(forwarded.size()-off),&written,nullptr) || written==0) break;
                        off+=written;
                    }
                    if(legacy_metadata_output) log.log("ffmpeg-metadata: ",trim(forwarded));
                    else if(log_stderr) log.log("ffmpeg-stderr: ",trim(forwarded));
                }
            }
            auto tail=legacy_metadata_output
                ? adapt_sagetv_metadata_chunk(pending,nullptr,0,true) : std::string();
            if(!tail.empty()) {
                DWORD written=0;
                if(parent_stderr!=INVALID_HANDLE_VALUE && parent_stderr!=nullptr)
                    WriteFile(parent_stderr,tail.data(),(DWORD)tail.size(),&written,nullptr);
                log.log("ffmpeg-metadata: ",trim(tail));
            }
            CloseHandle(err_rd);
        });
    }

    HANDLE hin=GetStdHandle(STD_INPUT_HANDLE);
    std::string buf;
    auto send_line=[&](const std::string& l){ std::string x=l+"\n"; DWORD n=0; WriteFile(wr,x.data(),(DWORD)x.size(),&n,nullptr); };
    bool stdin_pipe=true;
    // Raw media must not share the 50ms legacy-control polling cadence: a
    // 1024-byte read per poll caps DVD/media input below20KiB/s. Drain raw
    // input on its own bounded-buffer worker while the main thread continues
    // observing child exit. Stderr already has its independent drain above.
    // Peek before ReadFile keeps an idle-input worker cancellable without
    // closing the caller's stdin; the child job releases a blocked WriteFile.
    std::atomic<bool> raw_stop{false};
    std::thread raw_thread;
    if(!cc.enabled && hin!=INVALID_HANDLE_VALUE && hin!=nullptr) {
        HANDLE raw_wr=wr;
        wr=nullptr; // sole ownership transfers to the raw worker
        stdin_pipe=false;
        raw_thread=std::thread([hin,raw_wr,&raw_stop,&log](){
            char media[32768];
            while(!raw_stop.load()) {
                DWORD available=0;
                if(!PeekNamedPipe(hin,nullptr,0,nullptr,&available,nullptr)) break;
                if(!available) { Sleep(1); continue; }
                DWORD count=0;
                if(!ReadFile(hin,media,std::min<DWORD>((DWORD)sizeof(media),available),&count,nullptr) || !count) break;
                DWORD offset=0;
                while(offset<count && !raw_stop.load()) {
                    DWORD written=0;
                    if(!WriteFile(raw_wr,media+offset,count-offset,&written,nullptr) || !written) {
                        log.log("safety: ffmpeg stdin closed during raw media forwarding code=",GetLastError());
                        CloseHandle(raw_wr);return;
                    }
                    offset+=written;
                }
            }
            CloseHandle(raw_wr); // real upstream EOF is forwarded after drain
        });
    }
    for(;;) {
        DWORD wait=WaitForSingleObject(pi.hProcess,50);
        if(wait==WAIT_OBJECT_0) break;
        if(push && wr!=nullptr) {
            std::string command;
            {std::lock_guard<std::mutex> guard(push_mutex);command=push->poll();}
            if(!command.empty())send_line(command);
        }
        if(!stdin_pipe || hin==INVALID_HANDLE_VALUE || hin==nullptr) continue;
        DWORD avail=0;
        if(!PeekNamedPipe(hin,nullptr,0,nullptr,&avail,nullptr)) {
            stdin_pipe=false;
            if(push && cc.enabled){log.log("control: owned Push stdin EOF -> terminate child");TerminateProcess(pi.hProcess,0);}
            if(wr!=INVALID_HANDLE_VALUE && wr!=nullptr) { CloseHandle(wr); wr=nullptr; }
            continue;
        }
        if(!avail) continue;
        char tmp[1024]; DWORD n=0;
        if(!ReadFile(hin,tmp,(DWORD)std::min<DWORD>((DWORD)sizeof(tmp),avail),&n,nullptr) || n==0) { stdin_pipe=false; continue; }
        if(!cc.enabled) {
            DWORD off=0;
            while(off<n && wr!=nullptr) {
                DWORD written=0;
                if(!WriteFile(wr,tmp+off,n-off,&written,nullptr) || written==0) {
                    log.log("safety: ffmpeg stdin closed during raw media forwarding code=",GetLastError());
                    CloseHandle(wr); wr=nullptr;
                    break;
                }
                off+=written;
            }
        } else {
            buf.append(tmp,(size_t)n);
            size_t e;
            while((e=buf.find_first_of("\r\n"))!=std::string::npos) {
                auto line=buf.substr(0,e); size_t skip=1;
                if(e+1<buf.size() && buf[e]=='\r'&&buf[e+1]=='\n')skip=2;
                buf.erase(0,e+skip);
                auto t=trim(line); if(t.empty())continue;
                log.log("stdin: ",t);
                if(is_stop_cmd(cc,t)) {
                    log.log("control: stop -> TerminateProcess pid=",pi.dwProcessId);
                    TerminateProcess(pi.hProcess,0);
                } else if(starts_ci(t,"inactivefile")) {
                    if(cc.active && cc.inactive_action=="terminate_child") {
                        log.log("control: inactivefile -> terminate stock-follow child pid=",pi.dwProcessId);
                        TerminateProcess(pi.hProcess,0);
                    } else log.log("control: inactivefile consumed action=",cc.inactive_action);
                } else if(starts_ci(t,"videorateadapt")||starts_ci(t,"sagetv_videorateadapt")) {
                    if(!cc.rate_enabled) log.log("control: videorateadapt consumed (stream-copy/no rate-control encoder)");
                    else if(cc.rate_mode=="forward") send_line(t);
                    else log.log("control: videorateadapt ignored mode=",cc.rate_mode);
                } else send_line(t);
            }
        }
    }
    DWORD rc=1; GetExitCodeProcess(pi.hProcess,&rc);
    raw_stop.store(true);
    // Child exit can leave descendants holding pipe handles. Release only
    // this private job before joining workers; unrelated processes are intact.
    if(child_job) { CloseHandle(child_job); child_job=nullptr; }
    if(raw_thread.joinable()) raw_thread.join();
    if(metadata_thread.joinable()) metadata_thread.join();
    if(wr!=nullptr) CloseHandle(wr);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if(child_job) CloseHandle(child_job);
    return (int)rc;
}
#endif

static bool contains_decodable_video_start(const fs::path& input, size_t max_bytes) {
    std::ifstream f(input, std::ios::binary);
    if(!f) return false;
    std::vector<unsigned char> data(max_bytes);
    f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<size_t>(f.gcount()));
    bool mpeg2_sequence=false, mpeg2_picture=false;
    bool h264_sps=false, h264_idr=false;
    bool hevc_sps=false, hevc_irap=false;
    for(size_t i=0; i+4<data.size(); ++i) {
        size_t nal=i;
        if(data[i]==0 && data[i+1]==0 && data[i+2]==1) nal=i+3;
        else if(i+5<data.size() && data[i]==0 && data[i+1]==0 && data[i+2]==0 && data[i+3]==1) nal=i+4;
        else continue;
        const unsigned char b=data[nal];
        if(b==0xB3) mpeg2_sequence=true;
        else if(b==0x00) mpeg2_picture=true;
        const unsigned char h264_type=b & 0x1f;
        if(h264_type==7) h264_sps=true;
        else if(h264_type==5) h264_idr=true;
        const unsigned char hevc_type=(b >> 1) & 0x3f;
        if(hevc_type==33) hevc_sps=true;
        else if(hevc_type>=16 && hevc_type<=23) hevc_irap=true;
        if((mpeg2_sequence && mpeg2_picture) || (h264_sps && h264_idr) || (hevc_sps && hevc_irap)) return true;
    }
    return false;
}

static void wait_for_active_video(const Ini& ini, const fs::path& input, Logger& log) {
    if(!ini.get_bool("active_file","video_ready_gate",true)) return;
    const auto timeout=std::max<long long>(0,ini.get_ll("active_file","video_ready_timeout_ms",2500));
    const auto poll=std::max<long long>(10,ini.get_ll("active_file","video_ready_poll_ms",25));
    // Scan what is already available, up to this ceiling. This does not wait for
    // the file to reach the ceiling; it lets late PMT/video starts be detected
    // without imposing a fixed probe delay on normally formed live streams.
    const auto scan=static_cast<size_t>(std::max<long long>(188,ini.get_ll("active_file","video_ready_scan_bytes",5000000)));
    const auto started=std::chrono::steady_clock::now();
    do {
        if(contains_decodable_video_start(input,scan)) {
            const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
            log.log("active-file video-ready after ms=",ms," scan_bytes=",scan);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(poll));
    } while(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count()<timeout);
    log.log("WARNING active-file video-ready timeout ms=",timeout,"; launching FFmpeg fallback probe");
}

static bool ensure_windows_qsv_device(std::vector<std::string>& args,const Ini& ini,bool windows) {
    const auto codec=get_output_opt_value(args,{"-vcodec","-c:v","-codec:v"});
    if(!windows || !codec || *codec!="h264_qsv" || has_flag(args,"-hwaccel") ||
       has_flag(args,"-init_hw_device") || has_flag(args,"-qsv_device") ||
       has_flag(args,"-filter_hw_device")) return false;
    const auto device=trim(ini.get("hardware","windows_qsv_device","0"));
    if(device.empty() || device.size()>2 ||
       !std::all_of(device.begin(),device.end(),[](unsigned char c){return std::isdigit(c)!=0;}))return false;
    args.insert(args.begin(),{"-init_hw_device","qsv=vibe_win_qsv:hw,child_device_type=d3d11va,child_device="+device,
        "-filter_hw_device","vibe_win_qsv"});
    return true;
}

int main(int argc,char** argv){
    auto self=executable_path(); auto dir=self.parent_path(); auto platform=platform_info();
    if(argc>=2 && std::string(argv[1])=="--mim-version") {
        std::cout << "SageTV FFmpeg MIM " << MIM_VERSION << " (" << platform.name << ")\n";
        return 0;
    }
    bool dry_run = argc>=2 && std::string(argv[1])=="--mim-dry-run";
    bool status_query = argc>=2 && std::string(argv[1])=="--mim-status";
    bool capabilities_query = argc>=2 && std::string(argv[1])=="--mim-capabilities";
    bool hardware_test_query = argc>=2 && std::string(argv[1])=="--mim-hardware-test";
    bool vaapi_rate_test_query = argc>=2 && std::string(argv[1])=="--mim-qualify-vaapi-rate";
    fs::path ini_path=dir/"ffmpeg.real.ini";
    if(const char* e=std::getenv("SAGETV_FFMPEG_MIM_INI")) ini_path=e;
    Ini ini; if(!ini.load(ini_path)){ std::cerr<<"SageTV FFmpeg MIM: cannot load "<<ini_path<<"\n"; return 78; }
    auto forced=lower(trim(ini.get("platform","force_platform","auto")));
    if(forced!="auto" && !forced.empty()) platform.name=forced;
    if(status_query) {
        print_mim_status(dir,ini,platform.name);
        return 0;
    }
    std::string log_name=trim(ini.get("logging","file","./ffmpeg.real.log"));
    // v0.4.0 and earlier shipped SageTVFFmpegMIM.log as the default. Treat that
    // exact legacy default as migratable so an older INI does not preserve the
    // obsolete filename after deploying v0.4.1. Other custom filenames remain
    // user-controlled.
    if(log_name.empty() || ieq(log_name,"SageTVFFmpegMIM.log") || ieq(log_name,"./SageTVFFmpegMIM.log"))
        log_name="./ffmpeg.real.log";
    fs::path log_path=log_name; if(log_path.is_relative())log_path=dir/log_path;
    Logger log; log.init(log_path,ini.get_bool("logging","enabled",true));
    log.log("mim-start version=",MIM_VERSION," platform=",platform.name);
    auto real=resolve_config_path(dir,ini,platform,false), ffprobe=resolve_config_path(dir,ini,platform,true);
    if(capabilities_query) {
        print_mim_capabilities(dir,ini,platform,real,log);
        return 0;
    }
    if(hardware_test_query) return print_mim_hardware_test(dir,ini,platform,real,log);
    if(vaapi_rate_test_query)return qualify_vaapi_rate(real,ffprobe,log);
    if(!ini.get_bool("general","enabled",true)){ std::cerr<<"SageTV FFmpeg MIM is disabled in INI\n"; return 78; }
    if(!native_file_exists(real)){ std::cerr<<"SageTV FFmpeg MIM: real FFmpeg not found: "<<real<<"\n"; log.log("ERROR real FFmpeg missing ",real.string()); return 127; }
    std::vector<std::string> orig; for(int i=dry_run?2:1;i<argc;++i)orig.emplace_back(argv[i]);
    const auto push_audio_owner=get_opt_value(orig,{"-sagetvpushaudioowner"}).value_or("");
    if(!push_audio_owner.empty()&&(!PushRateBridge::handle(push_audio_owner)||
       !has_flag(orig,"-stdinctrl")||has_flag(orig,"-sagetvdirect")||has_flag(orig,"-sagetvdiscstream")||
       get_output_opt_value(orig,{"-f"}).value_or("")!="mpegts")){
        std::cerr<<"invalid_push_audio_owner\n";return 78;
    }
    remove_opt_value(orig,{"-sagetvpushaudioowner"});
    const auto push_owner=get_opt_value(orig,{"-sagetvpushowner"}).value_or("");
    const int push_ceiling=(int)parse_ll(get_opt_value(orig,{"-sagetvpushceiling"}).value_or("0"),0);
    const bool push_startup=get_opt_value(orig,{"-sagetvpushstartup"}).value_or("0")=="1";
    if(has_flag(orig,"-sagetvpushstartup")&&(push_owner.empty()||!push_startup)){std::cerr<<"invalid_push_startup\n";return 78;}
    if(!push_owner.empty()&&(!PushRateBridge::handle(push_owner)||!has_flag(orig,"-stdinctrl")||
       push_ceiling<250||push_ceiling>50000||get_output_opt_value(orig,{"-f"}).value_or("")!="mpegts")) {
        std::cerr<<"invalid_push_owner\n";return 78;
    }
    remove_opt_value(orig,{"-sagetvpushowner"});remove_opt_value(orig,{"-sagetvpushceiling"});
    remove_opt_value(orig,{"-sagetvpushstartup"});
    // Only the negotiated, owned Direct API may request a session policy.
    // Strip private values before FFmpeg; explicit policies never degrade to
    // an unrequested software/copy job or mutate another session's INI.
    if(auto selection=get_opt_value(orig,{"-sagetvencoderpolicy"})) {
        const auto policy=*selection;
        if((!has_flag(orig,"-sagetvdirect")&&push_owner.empty()) ||
           (policy!="server"&&policy!="prefer_hardware"&&policy!="software"&&policy!="hardware_only") ||
           (get_output_opt_value(orig,{"-c:v","-vcodec"}).value_or("copy")=="copy")) {
            std::cerr<<"invalid_session_encoder_policy\n";return 78;
        }
        ini.set("session","encoder_policy",policy);
        remove_opt_value(orig,{"-sagetvencoderpolicy"});
    }
    if(auto selection=get_opt_value(orig,{"-sagetvhardwarebackend"})) {
        const auto selected=*selection;
        if((!has_flag(orig,"-sagetvdirect")&&push_owner.empty()) ||
           (selected!="auto"&&selected!="qsv"&&selected!="vaapi"&&selected!="nvenc"&&selected!="amf"&&selected!="videotoolbox"&&selected!="d3d12va") ||
           get_output_opt_value(orig,{"-c:v","-vcodec"}).value_or("copy")=="copy" ||
           (selected!="auto"&&ini.get("session","encoder_policy","server")=="software")) {
            std::cerr<<"invalid_session_hardware_backend\n";return 78;
        }
        ini.set("session","hardware_backend",selected);
        remove_opt_value(orig,{"-sagetvhardwarebackend"});
    }
    // Administrators and container health checks commonly use GNU-style long
    // management flags, while FFmpeg itself accepts the historical single-dash
    // spelling. Normalize only the two unambiguous aliases before passthrough.
    for(auto& arg:orig) {
        if(arg=="--version") arg="-version";
        else if(arg=="--help") arg="-help";
    }
    if(ini.get_bool("logging","log_original_command",true))log.log("original: ",join_display(self,orig));
    bool stdinctrl=false,active=false; std::optional<fs::path> input; std::string backend;
    const auto startup_phase_begin=std::chrono::steady_clock::now();
    CaptionSideChannelSlot caption_slot;
    const bool caption_wait=has_flag(orig,"-sagetvwaitcaption");
    // The negotiated profile stores kbps, but stock SageTV expands its
    // videobitrate/audiobitrate properties to bare *bits per second* before
    // launching FFmpeg. Direct profile probes can still pass the original
    // small kbps numbers. Do not multiply an expanded 2500000/128000 again.
    if(caption_wait && push_owner.empty() && !has_flag(orig,"-sagetvruntimebitrate") &&
       !has_flag(orig,"-sagetvdirect") && !has_flag(orig,"-sagetvdiscstream") &&
       !orig.empty() && (orig.back()=="-" || orig.back()=="pipe:1") &&
       get_output_opt_value(orig,{"-f"}).value_or("")=="mpegts" &&
       requested_video_codec(orig).value_or("")=="mpeg4") {
        auto add_kbps_suffix=[&](const char* legacy,const char* explicit_option,long long maximum_kbps) {
            if(get_output_opt_value(orig,{explicit_option}))return;
            const auto option=find_opt(orig,{legacy},after_input_pos(orig));
            if(!option || *option+1>=orig.size())return;
            auto& value=orig[*option+1];
            if(value.empty() || !std::all_of(value.begin(),value.end(),
               [](unsigned char c){return c>='0' && c<='9';}))return;
            const long long number=parse_ll(value,0);
            if(number<1 || number>maximum_kbps)return;
            value+='k';
        };
        add_kbps_suffix("-b","-b:v",50000);
        add_kbps_suffix("-ab","-b:a",1000);
    }
    const bool push_fast_stop=has_flag(orig,"-sagetvpushfaststop");
    orig.erase(std::remove(orig.begin(),orig.end(),"-sagetvpushfaststop"),orig.end());
    const bool completed_eof_requested=has_flag(orig,"-sagetvcompletedloop");
    remove_flag(orig,"-sagetvcompletedloop");
    // Private negotiated profile hint, never forward it to either FFmpeg.
    orig.erase(std::remove(orig.begin(),orig.end(),"-sagetvwaitcaption"),orig.end());
    // Claim before choosing decode/filter stages, not after. This is the
    // existing optional listener protocol: no client reservation means no tap
    // and no change to legacy callers. Never mutate a live pool for dry-run.
    const auto initial_input=input_path_from_args(orig);
    const auto initial_codec=requested_video_codec(orig).value_or("copy");
    if(!dry_run && caption_tap_gpu_eligible(ini,platform,true,has_flag(orig,"-stdinctrl"),
       has_flag(orig,"-activefile"),initial_input,caption_wait) && !has_flag(orig,"-sagetvdirect") &&
       !has_flag(orig,"-sagetvdiscstream") && initial_codec!="copy" &&
       initial_input) {
        // Stock rebuilds the encoder BEFORE sending FLUSH to Android. Only a
        // negotiated Vibe profile may briefly wait for the optional client to
        // observe the old tap's EOF and reserve its replacement. Ordinary/old
        // callers have no new delay; no reservation still uses safe fallback.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(caption_wait?2000:0);
        do {
            caption_slot=claim_caption_side_channel(ini,mim_status_directory(dir,ini),current_process_id(),log);
            if(caption_slot.claimed() || std::chrono::steady_clock::now()>=deadline)break;
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        } while(true);
    }
    const auto caption_phase_end=std::chrono::steady_clock::now();
    std::vector<std::string> final_args;
    try { final_args=rewrite_args(ini,platform,dir,real,ffprobe,orig,log,stdinctrl,active,input,backend,caption_slot.claimed(),caption_wait,completed_eof_requested); }
    catch(const std::runtime_error&) { release_caption_side_channel(caption_slot,log);std::cerr<<"requested_encoder_unavailable\n";return 78; }
    if(!push_audio_owner.empty()&&(!input||(platform.name!="linux-x64"&&platform.name!="windows-x64")||
       !apply_owned_push_audio(mim_status_directory(dir,ini),push_audio_owner,*input,final_args))){
        release_caption_side_channel(caption_slot,log);std::cerr<<"push_audio_selection_unavailable\n";return 78;
    }
    if(!dry_run && stdinctrl)log.log("startup-phase pid=",current_process_id(),
        " phase=arguments_ready caption_wait_ms=",std::chrono::duration_cast<std::chrono::milliseconds>(
            caption_phase_end-startup_phase_begin).count(),
        " rewrite_ms=",std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-caption_phase_end).count());
    // MIM-WIN-001: automatic QSV session selection on a multi-Intel Windows
    // host chose the failing adapter (FrameType0/empty output). Explicit
    // D3D11 adapter0 passes the same real MPEG-2 source. Apply to software
    // frames only, including native Web argv; never overwrite caller devices,
    // hardware-frame ownership, another codec/platform or saved INI values.
    if(ensure_windows_qsv_device(final_args,ini,platform.name=="windows-x64"))
        log.log("compat: explicit Windows D3D11 QSV software-frame device");
    if(apply_wsl_vaapi_reference_guard(final_args,wsl_d3d12_vaapi_host()))
        log.log("compat: WSL D3D12 VAAPI zero-B one-reference output");
    // Own the final launch boundary, not just Sage's rewritten argument path:
    // Web HLS and its hardware probes supply complete FFmpeg argv and pass
    // through rewrite_args. They use the same verified driver/decoder pool.
    const char* intel_adapter=std::getenv("MESA_D3D12_DEFAULT_ADAPTER_NAME");
    const char* experimental_mpeg2=std::getenv("D3D12_MPEG2_EXPERIMENTAL");
    const bool tested_intel=platform.name=="linux-x64" && wsl_d3d12_vaapi_host() &&
        experimental_mpeg2 && std::string(experimental_mpeg2)=="1" && intel_adapter &&
        (std::string(intel_adapter)=="Intel(R) UHD Graphics 770" ||
         std::string(intel_adapter)=="Intel(R) Arc(TM) A750 Graphics");
    if(apply_intel_wsl_vaapi_filter_guard(final_args,tested_intel && intel_vaapi_rate_driver_verified()))
        log.log("compat: verified Intel WSL VAAPI uses one filter worker; hardware frames/captions retained");
    if(!active && platform.name=="linux-x64" && has_flag(orig,"-sagetvdirect"))
        align_direct_copy_seek(final_args,input,ffprobe,log);
    std::string completed_eof_limit;
    const auto eof_mux=get_output_opt_value(final_args,{"-f"}).value_or("");
    const bool eof_segment=eof_mux=="segment" &&
       get_output_opt_value(final_args,{"-segment_list_type"})=="m3u8";
    const bool eof_hls=eof_mux=="hls" &&
       get_output_opt_value(final_args,{"-hls_playlist_type"})=="event";
    // The Vibe-owned continuous Push profile is also an exact finite-file
    // output.  Bound its pipe before the WSL VAAPI driver's physical EOF;
    // ordinary stock/legacy Push is not eligible for this path.
    const bool eof_push=eof_mux=="mpegts" && caption_wait && push_fast_stop &&
       !has_flag(orig,"-sagetvdirect") && !has_flag(orig,"-sagetvdiscstream") &&
       !final_args.empty() && final_args.back()=="-";
    // Stock Fixed does not send the Vibe-only completed-loop flag. Its
    // completed-file pipe and caption tap are nevertheless the same bounded
    // WSL D3D12 VAAPI reader. Keep this automatic path limited to the exact
    // SageTV legacy MPEG-4 request; never reinterpret ordinary Push output.
    const bool eof_fixed=eof_mux=="mpegts" && !completed_eof_requested &&
       !push_fast_stop && has_flag(orig,"-stdinctrl") &&
       get_output_opt_value(orig,{"-vcodec"})=="mpeg4" &&
       !has_flag(orig,"-sagetvdirect") && !has_flag(orig,"-sagetvdiscstream") &&
       !final_args.empty() && final_args.back()=="-";
    const bool qualified_eof_path=(completed_eof_requested||eof_fixed) && !active && input &&
       ini.get_bool("stdinctrl","intel185_completed_eof_loop",true) &&
       mesa_d3d12_completed_eof_host() && (backend=="vaapi" || (eof_hls && backend=="passthrough")) &&
       get_output_opt_value(final_args,{"-c:v","-vcodec","-codec:v"})=="h264_vaapi" &&
       (eof_segment||eof_hls||eof_push||eof_fixed);
    if(qualified_eof_path) {
        // Segmented Direct was still entering the driver flush while closing
        // its final segment with a single-frame margin. Stop half a second
        // earlier on this transport only; HLS, Push and Fixed retain one frame.
        if(auto limit=completed_eof_output_limit(ffprobe,*input,final_args,log,
                eof_segment?0.5:0.0)) {
            completed_eof_limit=*limit;
            set_input_opt(final_args,{"-stream_loop"},"-stream_loop","1");
            set_output_opt(final_args,{"-t"},"-t",completed_eof_limit);
            // Web HLS carries an independently muxed original-video caption
            // tap. Bound that output too; otherwise it can cross physical EOF.
            if(eof_hls) {
                auto caption_mux=find_opt(final_args,{"-f"},after_input_pos(final_args)+2);
                while(caption_mux && (*caption_mux+2>=final_args.size() ||
                      final_args[*caption_mux+1]!="mpegts" || final_args[*caption_mux+2]!="pipe:1"))
                    caption_mux=find_opt(final_args,{"-f"},*caption_mux+1);
                if(caption_mux)final_args.insert(final_args.begin()+*caption_mux,{"-t",completed_eof_limit});
            }
        } else if(completed_eof_requested) {
            release_caption_side_channel(caption_slot,log);
            std::cerr<<"completed_eof_guard_unavailable\n";
            return 78;
        }
    }
    if(completed_eof_requested && completed_eof_limit.empty())
        log.log("compat: completed EOF loop not applied (host, source or output unqualified)");
    if(dry_run) {
        if(ini.get_bool("logging","log_final_command",true))
            log.log("final backend=",backend," cmd=",join_display(real,final_args));
        std::cout << "backend=" << backend << "\n" << join_display(real,final_args) << "\n";
        return 0;
    }

    std::string active_seek_preroll;
    if(!prepare_active_ts_seek(final_args,ffprobe,input,active,platform.name,log,active_seek_preroll)) {
        release_caption_side_channel(caption_slot,log);
        log.log("active-file seek unavailable: bounded packet/window validation failed");
        std::cerr<<"active_file_seek_unavailable\n";return 78;
    }

    const auto started_ms=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const long long mim_pid=current_process_id();
    const auto encoder=get_opt_value(final_args,{"-vcodec","-c:v","-codec:v"}).value_or("");
    const auto output_format=get_output_opt_value(final_args,{"-f"}).value_or("");
    const bool status_hardware_decode=has_flag(final_args,"-hwaccel");
    const fs::path status_dir=mim_status_directory(dir,ini);
    const fs::path active_status=status_dir/("job-"+std::to_string(mim_pid)+".json");
    if(stdinctrl && is_encode_backend(backend) &&
       (!has_flag(orig,"-sagetvruntimebitrate") || has_flag(orig,"-stdinctrl"))) {
        if(!caption_slot.claimed())caption_slot=claim_caption_side_channel(ini,status_dir,mim_pid,log);
        if(completed_eof_requested && has_flag(orig,"-sagetvdirect") &&
           ini.get_bool("closed_captions","preserve_a53cc",true) && backend=="vaapi" &&
           !caption_slot.claimed()) {
            log.log("compat: completed Intel WSL Direct caption tap unavailable; refusing uncaptioned hardware output");
            std::cerr<<"completed_eof_caption_tap_unavailable\n";
            return 78;
        }
        append_caption_side_channel_output(final_args,ini,caption_slot,active_seek_preroll,completed_eof_limit);
    }
    else if(caption_slot.claimed()) {
        release_caption_side_channel(caption_slot,log);
        caption_slot=CaptionSideChannelSlot{};
    }
    int warmup_target_kbps=0;
    fs::path warmup_playlist;
    if(!active && completed_eof_requested && has_flag(orig,"-sagetvdirect") &&
       !has_flag(orig,"-sagetvruntimebitrate") && stdinctrl && backend=="vaapi" &&
       get_output_opt_value(final_args,{"-c:v","-vcodec","-codec:v"}).value_or("")=="h264_vaapi" &&
       get_output_opt_value(final_args,{"-f"}).value_or("")=="segment" &&
       ini.get_bool("stdinctrl","wsl_vaapi_warm_start",true)) {
        const auto requested=get_output_opt_value(final_args,{"-b:v","-b"});
        const auto playlist=get_output_opt_value(final_args,{"-segment_list"});
        const auto device=get_opt_value(final_args,{"-vaapi_device"});
        const auto bps=requested?parse_bitrate_bps(*requested):std::nullopt;
        if(bps && *bps>1000000 && *bps<=20000000 && playlist && device &&
           wsl_vaapi_amd_adapter(real,*device) &&
           native_rate_capability(platform.name,"h264_vaapi",real,dir/"cache/capabilities",log)) {
            warmup_target_kbps=(int)(*bps/1000);
            warmup_playlist=*playlist;
            set_output_opt(final_args,{"-b:v","-b"},"-b:v","1000k");
            set_output_opt(final_args,{"-maxrate","-maxrate:v"},"-maxrate","1000k");
            set_output_opt(final_args,{"-bufsize","-bufsize:v"},"-bufsize","1000k");
            set_output_opt(final_args,{"-rc_mode"},"-rc_mode","CBR");
            set_output_opt(final_args,{"-bf"},"-bf","0");
            set_output_opt(final_args,{"-refs"},"-refs","1");
            set_output_opt(final_args,{"-sagetv_runtime_rate"},"-sagetv_runtime_rate","1");
            if(!has_flag(final_args,"-sagetvratectrl"))final_args.insert(final_args.begin(),"-sagetvratectrl");
            log.log("compat: WSL AMD VAAPI cold-start rate guard initial_kbps=1000 target_kbps=",
                    warmup_target_kbps," same_encoder=true");
        }
    }
    if(ini.get_bool("logging","log_final_command",true))
        log.log("final backend=",backend," cmd=",join_display(real,final_args));
    const auto caption_port=caption_slot.claimed()
        ? std::optional<int>(caption_slot.port) : std::nullopt;
    const auto running_status=mim_status_record(platform.name,mim_pid,"running",backend,encoder,
        status_hardware_decode,active,input,output_format,started_ms,caption_port);
    atomic_write_text(active_status,running_status);
    atomic_write_text(status_dir/"last.json",running_status);
    if(is_encode_backend(backend)) atomic_write_text(status_dir/"last-transcode.json",running_status);

    if(active && input) wait_for_active_video(ini,*input,log);

    ControlConfig cc; cc.enabled=stdinctrl&&ini.get_bool("stdinctrl","enabled",true); cc.case_insensitive=ini.get_bool("stdinctrl","case_insensitive",true); cc.rate_enabled=has_flag(final_args,"-sagetvratectrl"); cc.rate_mode=lower(ini.get("stdinctrl","videorateadapt_mode","forward")); cc.inactive_action=lower(ini.get("active_file","inactivefile_action","terminate_child")); cc.active=active; cc.isolate_child_process=ini.get_bool("safety","isolate_child_process",true); cc.terminate_grace_ms=ini.get_ll("safety","terminate_grace_ms",2000);
    if(cc.enabled && cc.rate_enabled && cc.rate_mode=="forward") {
        cc.warmup_playlist=warmup_playlist;
        cc.warmup_initial_kbps=warmup_target_kbps?1000:0;
        cc.warmup_target_kbps=warmup_target_kbps;
    }
    std::error_code fast_stop_input_error;
    const bool fast_stop_regular=input && fs::is_regular_file(*input,fast_stop_input_error)
        && !fast_stop_input_error;
    cc.fast_parent_stop=push_fast_stop && platform.name=="linux-x64" && cc.enabled
        && cc.isolate_child_process && fast_stop_regular && !active
        && !has_flag(orig,"-sagetvdirect") && !has_flag(orig,"-sagetvdiscstream")
        && !orig.empty() && (orig.back()=="-" || orig.back()=="pipe:1")
        && is_encode_backend(backend);
    if(has_flag(orig,"-sagetvruntimebitrate")) {
        const bool qualified=runtime_rate_encoder_qualified(platform.name,encoder,has_flag(final_args,"-sagetvamfratectrl"),get_output_opt_value(final_args,{"-sagetv_runtime_rate"})=="1") && cc.enabled && cc.rate_enabled
            && cc.rate_mode=="forward" && ini.get_bool("stdinctrl","runtime_bitrate_control",false);
        std::cerr<<(qualified?"VIBE_RATE_CONTROL revision=1 encoder="+encoder:"VIBE_RATE_CONTROL unavailable")<<"\n";
    }
    for(auto s:split_csv(ini.get("stdinctrl","stop_commands","STOP,QUIT,Q")))cc.stop.insert(cc.case_insensitive?lower(s):s);
    PushRateBridge push;
    bool push_startup_failed=false;
    push.encoder=encoder;
    if(!dry_run&&!push_owner.empty()&&runtime_rate_encoder_qualified(platform.name,encoder,has_flag(final_args,"-sagetvamfratectrl"),get_output_opt_value(final_args,{"-sagetv_runtime_rate"})=="1")&&
       cc.enabled&&cc.rate_enabled&&cc.rate_mode=="forward"&&input&&push_rate_source_qualified(platform.name,active)){
       const auto source_key=owned_push_rate_source_identity(*input,active);
       const bool applicable=push_startup&&!source_key.empty();
       const bool owned=push.begin(status_dir,push_owner,push_ceiling,source_key,applicable);
       push_startup_failed=applicable&&!owned;
       if(push_startup_failed)log.log("owned Push startup refused: owner/source/policy/memory custody unavailable");
       if(owned){
        if(push.startup_memory_clock_rollback)log.log("owned Push startup: wall clock moved backward; valid memory treated as stale, conservative kbps=",push.current);
        if(push.current!=push_ceiling){
            apply_owned_push_startup_rate(final_args,push.current);
            log.log("owned Push startup policy selected kbps=",push.current," ceiling=",push_ceiling);
            if(ini.get_bool("logging","log_command",true))log.log("owned Push effective cmd=",join_display(real,final_args));
        }
        remove_opt_value(final_args,{"-progress"});
        final_args.insert(final_args.begin(),{"-progress",push.progress.string(),"-nostats"});
       }
    }
#ifdef _WIN32
    bool hardware_runtime_failure=false;
    int rc=push_startup_failed?78:run_child_windows(real,final_args,cc,log,backend=="metadata",
                             ini.get_bool("logging","log_ffmpeg_stderr",true),
                             windows_priority_class(orig),hardware_runtime_failure,push.active?&push:nullptr);
#else
    bool hardware_runtime_failure=false;
    int rc=push_startup_failed?78:run_child_posix(real,final_args,cc,log,
        ini.get_bool("logging","log_ffmpeg_stderr",true),backend=="metadata",
        hardware_runtime_failure,push.active?&push:nullptr);
#endif
    push.stop();
    log.log("child exit rc=",rc);
    if(rc!=0 && stdinctrl && hardware_runtime_failure)
        quarantine_runtime_backend(ini,real,dir/"cache/capabilities",log,
                                   backend,encoder,rc);
    else if(rc!=0 && stdinctrl && backend!="software" && is_encode_backend(backend))
        log.log("hardware runtime quarantine skipped: no device-failure diagnostic backend=",
                backend," rc=",rc);
    const auto stopped_status=mim_status_record(platform.name,mim_pid,"stopped",backend,
        encoder,status_hardware_decode,active,input,output_format,started_ms,caption_port,rc);
    atomic_write_text(status_dir/"last.json",stopped_status);
    if(is_encode_backend(backend)) atomic_write_text(status_dir/"last-transcode.json",stopped_status);
    std::error_code status_remove_error;
    fs::remove(active_status,status_remove_error);
    release_caption_side_channel(caption_slot,log);
    // A failed transcoder must be contained as a playback EOF, never promoted
    // into a MiniPlayer/server process failure. SageTV requested -stdinctrl on
    // realtime transcoder jobs, so limit this normalization to that original
    // contract. Native owned Web rate control also sets stdinctrl internally;
    // its process monitor needs the actual error instead of a successful EOF.
    // Owned Android Direct/HLS also requests -stdinctrl for rate commands;
    // that explicit provider owner is not the stock MiniPlayer EOF contract.
    if(rc!=0 && stdinctrl && has_flag(orig,"-stdinctrl") &&
       !has_flag(orig,"-sagetvdirect") &&
       ini.get_bool("safety","clean_exit_on_ffmpeg_failure",true)) {
        log.log("safety: contained ffmpeg failure rc=",rc," -> MIM exit rc=0 (MiniPlayer receives EOF/no video)");
        return 0;
    }
    return rc;
}
