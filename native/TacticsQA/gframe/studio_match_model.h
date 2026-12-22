#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ygo {
inline constexpr const char* StudioOpeningModelVersion="v21_family_weekly_tw_only";
inline std::vector<std::string_view> StudioOpeningColumns(std::string_view line) {
    std::vector<std::string_view> out;
    while(true) {
        const auto tab=line.find('\t');
        out.push_back(line.substr(0,tab));
        if(tab==line.npos) return out;
        line.remove_prefix(tab+1);
    }
}
inline bool StudioOpeningInput(const std::filesystem::path& path,std::string& bytes,size_t limit) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file) return false;
    const auto n=file.tellg();
    if(n<=0 || n>static_cast<std::streamoff>(limit)) return false;
    bytes.resize(static_cast<size_t>(n));
    file.seekg(0);
    return bool(file.read(bytes.data(),n));
}
template<class T>
inline bool StudioOpeningNumber(std::string_view in,T& out) {
    const auto r=std::from_chars(in.data(),in.data()+in.size(),out);
    return !in.empty() && r.ec==std::errc{} && r.ptr==in.data()+in.size();
}
inline bool StudioOpeningKey(std::string_view in) {
    if(in.empty() || in.size()>200) return false;
    return std::all_of(in.begin(),in.end(),[](unsigned char ch){return ch>=32 && ch!=127;});
}
inline std::optional<int> StudioOpeningDate(std::string_view in) {
    if(in.size()!=10 || in[4]!='-' || in[7]!='-') return {};
    int y=0; unsigned m=0,d=0;
    if(!StudioOpeningNumber(in.substr(0,4),y) || y<2000 || y>2100 ||
       !StudioOpeningNumber(in.substr(5,2),m) || !StudioOpeningNumber(in.substr(8,2),d)) return {};
    const auto leap=[](int year) { return year%4==0 && (year%100!=0 || year%400==0); };
    constexpr std::array<unsigned,12> daysPerMonth{31,28,31,30,31,30,31,31,30,31,30,31};
    if(m<1 || m>12 || d<1 || d>daysPerMonth[m-1]+(m==2 && leap(y))) return {};
    int days=0;
    for(int year=1970;year<y;++year) days+=365+leap(year);
    for(unsigned month=1;month<m;++month) days+=daysPerMonth[month-1]+(month==2 && leap(y));
    return days+static_cast<int>(d)-1;
}
template<class F>
inline bool StudioOpeningEachLine(std::string_view bytes,const F& accept) {
    unsigned n=0;
    while(!bytes.empty()) {
        const auto next=bytes.find('\n');
        auto line=bytes.substr(0,next);
        if(!line.empty() && line.back()=='\r') line.remove_suffix(1);
        if(!accept(line,n++)) return false;
        if(next==bytes.npos) break;
        bytes.remove_prefix(next+1);
    }
    return n>0;
}
struct StudioOpeningFrozenModel {
    double weeklyWeight=0;
    std::map<std::string,double,std::less<>> scores;
    std::map<int,std::map<std::string,unsigned,std::less<>>> reports;
    bool load(const std::filesystem::path& path) {
        std::string bytes;
        if(!StudioOpeningInput(path,bytes,1024u*1024u)) return false;
        StudioOpeningFrozenModel candidate;
        const bool valid=StudioOpeningEachLine(bytes,[&](std::string_view line,unsigned n) {
            const auto f=StudioOpeningColumns(line);
            if(n==0) return f.size()==3 && f[0]=="DUEL_STUDIO_MATCH_V21" && f[1]==StudioOpeningModelVersion &&
                StudioOpeningNumber(f[2],candidate.weeklyWeight) && std::isfinite(candidate.weeklyWeight) &&
                std::abs(candidate.weeklyWeight)<=20;
            if(f.size()==3 && f[0]=="D" && StudioOpeningKey(f[1])) {
                double v=0;
                return StudioOpeningNumber(f[2],v) && std::isfinite(v) && std::abs(v)<=100 &&
                    candidate.scores.emplace(std::string(f[1]),v).second;
            }
            if(f.size()==4 && f[0]=="W" && StudioOpeningKey(f[2])) {
                const auto date=StudioOpeningDate(f[1]);
                unsigned count=0;
                return date && StudioOpeningNumber(f[3],count) && count<=100000 &&
                    candidate.reports[*date].emplace(std::string(f[2]),count).second;
            }
            return false;
        });
        if(!valid || candidate.scores.empty()) return false;
        *this=std::move(candidate);
        return true;
    }
    std::optional<double> probability(std::string_view lower,std::string_view upper,int today) const {
        const auto a=scores.find(lower),b=scores.find(upper);
        if(a==scores.end() || b==scores.end()) return {};
        double delta=a->second-b->second;
        auto r=reports.lower_bound(today);
        if(r!=reports.begin()) {
            --r;
            if(today-r->first<=90) {
                const auto count=[&](std::string_view key) {
                    const auto row=r->second.find(key);
                    return row==r->second.end() ? 0u : row->second;
                };
                delta+=weeklyWeight*(std::log1p(count(lower))-std::log1p(count(upper)));
            }
        }
        return 1.0/(1.0+std::exp(-delta));
    }
};
using StudioOpeningDeck=std::array<std::vector<uint32_t>,3>;
inline std::optional<StudioOpeningDeck> StudioOpeningReadDeck(const std::filesystem::path& path) {
    std::string bytes;
    if(!StudioOpeningInput(path,bytes,16384)) return {};
    StudioOpeningDeck deck;
    int zone=-1;
    const bool ok=StudioOpeningEachLine(bytes,[&](std::string_view line,unsigned) {
        if(line.empty() || line.rfind("#created by ",0)==0 ||
           line.rfind("#Duel Studio practice ",0)==0) return true;
        if((line=="#main" && zone==-1) || (line=="#extra" && zone==0) || (line=="!side" && zone==1)) {
            ++zone; return true;
        }
        uint32_t code=0;
        if(zone<0 || !StudioOpeningNumber(line,code) || !code || deck[zone].size()>=60) return false;
        deck[zone].push_back(code);
        return true;
    });
    if(!ok || zone!=2 || deck[0].size()<40 || deck[1].size()>15 || deck[2].size()>15) return {};
    for(auto& z:deck) std::sort(z.begin(),z.end());
    return deck;
}
struct StudioOpeningRegistration {
    std::array<std::string,2> keys;
    std::array<StudioOpeningDeck,2> decks;
    bool load(const std::filesystem::path& studio) {
        std::string bytes;
        if(!StudioOpeningInput(studio/"opening-match-pair.tsv",bytes,4096)) return false;
        unsigned rows=0;
        const bool ok=StudioOpeningEachLine(bytes,[&](std::string_view line,unsigned n) {
            ++rows;
            const auto f=StudioOpeningColumns(line);
            if(n==0) return f.size()==2 && f[0]=="DUEL_STUDIO_PUBLIC_PAIR_V1" && f[1]=="2026.10 OCG";
            if(n>2 || f.size()!=3 || f[0]!=(n==1?"A":"B") ||
               !StudioOpeningKey(f[1]) || f[2].size()<12 || f[2].rfind("https://",0)!=0) return false;
            keys[n-1]=std::string(f[1]);
            return true;
        });
        if(!ok || rows!=3) return false;
        auto a=StudioOpeningReadDeck(studio/"opening-public-a.ydk");
        auto b=StudioOpeningReadDeck(studio/"opening-public-b.ydk");
        if(!a || !b || *a==*b) return false;
        decks={std::move(*a),std::move(*b)};
        return true;
    }
    std::optional<std::array<std::string_view,2>> bind(const StudioOpeningDeck& lower,const StudioOpeningDeck& upper) const {
        if(lower==decks[0] && upper==decks[1]) return std::array<std::string_view,2>{keys[0],keys[1]};
        if(lower==decks[1] && upper==decks[0]) return std::array<std::string_view,2>{keys[1],keys[0]};
        return {};
    }
};
inline std::optional<std::string_view> StudioOpeningRegisteredKey(const StudioOpeningRegistration& pair,
    const std::filesystem::path& studio,const StudioOpeningDeck& deck) {
    if(deck==pair.decks[0]) return pair.keys[0];
    if(deck==pair.decks[1]) return pair.keys[1];
    static constexpr std::array<std::pair<std::string_view,std::string_view>,2> stock{{
        {"opening-npc-elfnote.ydk","elfnote"},
        {"opening-npc-sky-striker.ydk","sky striker"}
    }};
    for(const auto& profile:stock) {
        const auto registered=StudioOpeningReadDeck(studio/profile.first);
        if(registered && deck==*registered) return profile.second;
    }
    return {};
}
}
