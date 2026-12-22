#pragma once
#include <algorithm>
#include "studio_forecast.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace ygo {
// Only public, resolved plays enter the route dictionary. Never read a future
// replay packet or an opponent's private hand. Keys use engine seats.
struct StudioRoutes {
    using Step=std::tuple<unsigned,unsigned,unsigned>;
    std::map<Step,unsigned> counts;
    std::set<uint64_t> games;
    bool loaded=false;
    void load() {
        if(loaded) return;
        loaded=true;
        std::ifstream input("studio/series-routes-v1.tsv");
        uint64_t game;
        unsigned tag,from,to;
        while(counts.size()<60000 && input>>game>>tag>>from>>to) {
            games.insert(game);
            ++counts[{tag,from,to}];
        }
    }
    void remember(uint64_t game,const std::set<Step>& steps) {
        if(steps.empty() || games.count(game) || counts.size()>=60000 || games.size()>=5000) return;
        std::ofstream file("studio/series-routes-v1.tsv",std::ios::app);
        if(!file) return;
        for(auto [tag,from,to]:steps) {
            file<<game<<'\t'<<tag<<'\t'<<from<<'\t'<<to<<'\n';
            ++counts[{tag,from,to}];
        }
        games.insert(game);
    }
};
inline StudioRoutes studioRoutes;
struct StudioMomentum {
    struct Play {
        unsigned side=0,id=0,tag=0;
        bool hand=false,disabled=false,solved=false;
    };
    struct Side {
        std::map<unsigned,unsigned> previous;
        int tempo=0,penalty=0;
        bool interrupted=false;
        unsigned stoppedCard=0;
        int recovery=0;
    };
    StudioBuilds builds{};
    unsigned stamp=0;
    Side sides[2];
    std::array<Play,256> chain{};
    Play summon;
    std::set<StudioRoutes::Step> steps;
    uint64_t fingerprint=1469598103934665603ULL;
    unsigned active=2, noticeSide=0;
    std::wstring notice;
    bool ready=false;
    unsigned generation=0;
    unsigned resolving=0;
    unsigned attackSide=2;
    void reset() {
        const auto next=generation+1;
        *this=StudioMomentum{};
        generation=next;
        studioRoutes.load();
    }
    void note(unsigned seat,const wchar_t* text) {
        noticeSide=seat;
        notice=text;
    }
    void turn(unsigned seat) {
        if(active<2 && sides[active].interrupted) {
            auto& stalled=sides[active];
            stalled.penalty=std::min(115,stalled.penalty+28);
            note(active,L"受阻後未再展開");
        }
        active=seat;
        for(auto& side:sides) {
            side.previous.clear();
            side.tempo/=3;
            side.penalty/=2;
            side.interrupted=false;
            side.recovery=0;
        }
    }
    void played(Play p,bool summoned) {
        if(p.side>1 || !p.id || p.disabled) return;
        fingerprint=(fingerprint^(uint64_t(p.id)*2+p.side))*1099511628211ULL;
        auto& side=sides[p.side];
        const auto family=builds[p.side].family;
        const auto& recipe=studioRecipes[family];
        const auto contains=[&](const auto& ids) {
            return std::find(ids.begin(),ids.end(),p.id)!=ids.end();
        };
        const bool starter=contains(recipe.access);
        if(family && (starter || contains(recipe.signature))) p.tag=0x10000+family;
        bool familiar=false;
        if(p.tag) {
            auto& prior=side.previous[p.tag];
            if(prior && prior!=p.id) {
                const StudioRoutes::Step step{p.tag,prior,p.id};
                familiar=studioRoutes.counts.count(step)>0;
                if(steps.size()<512) steps.insert(step);
            }
            prior=p.id;
        }
        // Rebuilding a board after a stop erodes its temporary impact.
        if(side.interrupted && (summoned || (p.tag && p.id!=side.stoppedCard))) {
            side.recovery+=summoned?2:1;
            if(side.recovery>=2) {
                side.penalty/=3;
                side.interrupted=false;
                note(p.side,L"受阻後重新展開");
            } else note(p.side,L"受阻後嘗試續展");
        } else if(familiar) note(p.side,L"走出曾見的系列連段");
        else if(starter) note(p.side,L"核心起動卡結算");
        else if(summoned) note(p.side,L"召喚成功");
        else if(p.tag) note(p.side,L"系列效果結算");
        const int weight=(summoned?10:0)+(p.tag?7:0)+(familiar?6:0)+(starter?6:0);
        side.tempo=std::min(80,side.tempo+weight);
    }
    void negate(unsigned link,bool targeted=false) {
        if(!link || link>=chain.size()) return;
        auto& victim=chain[link];
        if(!victim.id || victim.disabled || victim.side>1) return;
        victim.disabled=true;
        auto& side=sides[victim.side];
        // Only claim a direct hand response for an adjacent, surviving
        // chain negator. Targeted and continuous effects may be ambiguous.
        const auto& response=chain[(link+1)%chain.size()];
        const bool direct=(resolving==link+1) && response.hand && response.side!=victim.side && !response.disabled &&
            (response.id==14558127 || response.id==14558128 || response.id==73642296 ||
             response.id==38814750);
        const auto& access=studioRecipes[builds[victim.side].family].access;
        const bool core=std::find(access.begin(),access.end(),victim.id)!=access.end();
        side.stoppedCard=victim.id;
        side.recovery=0;
        side.penalty=std::min(95,side.penalty+(core?63:victim.tag?47:25));
        side.interrupted=true;
        note(victim.side,(direct || targeted)?L"遭手坑攔截，觀察續展":L"效果遭無效，觀察續展");
    }
    int estimate(int prior,unsigned lower,int lpDiff,int start,int handDiff,int monsters,int backrow,int attacks) const {
        const auto& a=sides[lower];
        const auto& b=sides[1-lower];
        const double state=1.35*lpDiff/std::max(1,start)+0.16*handDiff+0.23*monsters+
            0.09*backrow+0.07*std::clamp(attacks/1000.,-7.,7.)+
            (a.tempo-b.tempo-a.penalty+b.penalty)/180.;
        const double odds=std::log(double(std::clamp(prior,10,990))/(1000-std::clamp(prior,10,990)));
        return std::clamp(int(std::lround(1000/(1+std::exp(-odds-state)))),10,990);
    }
};
inline StudioMomentum studioMomentum;
}
