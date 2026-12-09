#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace active_ts_seek {
inline std::optional<double> number(const std::string& text) {
    const auto begin=text.find_first_not_of(" \t\r\n"),end=text.find_last_not_of(" \t\r\n");
    if(begin==std::string::npos)return std::nullopt;
    const auto value=text.substr(begin,end-begin+1);
    try { size_t used=0;double n=std::stod(value,&used);
        if(used==value.size()&&std::isfinite(n))return n;
    } catch(...) {} return std::nullopt;
}
inline std::map<std::string,std::string> fields(const std::string& line) {
    std::map<std::string,std::string> out;std::istringstream in(line);std::string item;
    while(std::getline(in,item,'|')) {auto at=item.find('=');
        if(at!=std::string::npos)out[item.substr(0,at)]=item.substr(at+1);
    } return out;
}
inline std::optional<double> start_time(const std::string& text) {
    std::istringstream in(text);std::string line;
    while(std::getline(in,line)){auto f=fields(line);auto p=f.find("start_time");
        if(p!=f.end())return number(p->second);
    } return std::nullopt;
}
struct Plan { long long offset; double source_start; double key_pts; };
inline std::optional<Plan> plan(const std::string& probe,double requested,long long file_size) {
    const auto start=start_time(probe);
    if(!start||!std::isfinite(requested)||requested<=0||file_size<=0)return std::nullopt;
    std::optional<Plan> best;std::istringstream in(probe);std::string line;
    while(std::getline(in,line)) {
        auto f=fields(line);if(f["flags"].find('K')==std::string::npos)continue;
        auto pts=number(f["pts_time"]);if(!pts||*pts>requested+*start-.25)continue;
        long long pos=-1;try {size_t used=0;pos=std::stoll(f["pos"],&used);
            if(used!=f["pos"].size())continue;
        }catch(...){continue;}
        if(pos<0||pos>=file_size||pos%188!=0)continue;
        // Include PAT/PMT and sequence-header discovery before the keyframe.
        const auto offset=std::max(0LL,pos-188*512)/188*188;
        if(!best||*pts>best->key_pts)best=Plan{offset,*start,*pts};
    } return best;
}
inline std::optional<double> preroll(const Plan& p,double requested,const std::string& fragment) {
    auto start=start_time(fragment);if(!start)return std::nullopt;
    double value=requested+p.source_start-*start;
    if(!std::isfinite(value)||value<0||value>8)return std::nullopt;
    return value;
}
}
