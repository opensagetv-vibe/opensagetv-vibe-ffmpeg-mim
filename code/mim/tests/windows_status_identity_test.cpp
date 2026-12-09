#define main mim_entrypoint_for_test
#include "../sagetv_ffmpeg_mim.cpp"
#undef main
#include <cassert>
int main(){
    constexpr uint64_t now_ms=1796600000000ULL;
    constexpr uint64_t creation=(now_ms+11644473600000ULL)*10000ULL;
    const auto legacy=std::string("{\"mimPid\":123,\"startedEpochMs\":")+std::to_string(now_ms)+"}";
    const auto exact=std::string("{\"mimPid\":123,\"processStartTicks\":")+std::to_string(creation)+"}";
    assert(windows_status_identity_matches(123,legacy,creation));
    assert(!windows_status_identity_matches(123,legacy,creation+10000));
    assert(windows_status_identity_matches(123,exact,creation));
    assert(!windows_status_identity_matches(123,exact,creation+1));
    assert(!windows_status_identity_matches(124,exact,creation));
    assert(!windows_status_identity_matches(123,exact,0));
    for(const auto& bad:{"{}","{\"mimPid\":123}","{\"mimPid\":123,\"processStartTicks\":null}","{\"mimPid\":123,\"processStartTicks\":1,\"processStartTicks\":2}","{\"mimPid\":123,\"startedEpochMs\":-1}","{\"mimPid\":123,\"startedEpochMs\":9999999999999999999999999999}"})
        assert(!windows_status_identity_matches(123,bad,creation));
#ifdef _WIN32
    auto pid=current_process_id();auto start=windows_process_start_ticks(pid);assert(start);
    const auto live=mim_status_record("windows-x64",pid,"running","copy","copy",false,false,{},"mpegts",static_cast<long long>(now_ms));
    assert(status_unsigned(live,"processStartTicks")==start);
    assert(windows_status_identity_matches(pid,live,start));
    assert(!windows_status_identity_matches(pid,live,start+1));
#endif
    std::cout<<"PASS Windows exact creation identity, reused legacy PID, malformed/missing guards; no process mutation\n";
}
