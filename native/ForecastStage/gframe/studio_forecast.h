#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <cstdint>
#include <fstream>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace ygo {
struct StudioRecipe {
    std::wstring name;
    std::vector<unsigned> signature,access;
    std::array<int,6> results{};
    int season=0;
};
struct StudioResult {
    unsigned time,first,second,won;
};
#include "studio_evidence.inc"

struct StudioBuild {
    unsigned family=0;
    double access=0,interaction=0;
};
inline StudioBuild studioIdentify(const std::vector<uint32_t>& main,unsigned hand=5) {
    StudioBuild build;
    if(main.size()<40 || main.size()>60 || !hand || hand>main.size()) return build;
    const std::set<unsigned> cards(main.begin(),main.end());
    int best=2;
    for(unsigned i=1;i<studioRecipes.size();++i) {
        int matches=0;
        for(auto id:studioRecipes[i].signature) matches+=cards.count(id);
        if(matches>best) { best=matches; build.family=i; }
        else if(matches==best) build.family=0;
    }
    auto probability=[&](const std::vector<unsigned>& ids) {
        unsigned hits=0;
        for(auto id:main) if(std::find(ids.begin(),ids.end(),id)!=ids.end()) ++hits;
        double miss=1;
        for(unsigned i=0;i<hand;++i) {
            if(main.size()-i<=hits) return 1.;
            miss*=1.-double(hits)/(main.size()-i);
        }
        return 1.-miss;
    };
    build.access=probability(studioRecipes[build.family].access);
    build.interaction=probability({14558127,14558128,73642296,38814750,97268402,10045474,52038441,59438930,94145021});
    return build;
}
struct StudioForecast {
    int score=500,meetings=0,matched=0,history=0;
    bool seasonal=false;
};
using StudioBuilds=std::array<StudioBuild,2>;

inline std::vector<StudioResult> studioPastResults() {
    std::vector<StudioResult> rows=studioArchive;
    std::ifstream stream("studio/match-history-v2.tsv");
    StudioResult row{};
    while(rows.size()<50000 && stream>>row.time>>row.first>>row.second>>row.won) {
        if(row.first && row.second && row.first<studioRecipes.size() &&
           row.second<studioRecipes.size() && row.won<2) rows.push_back(row);
    }
    return rows;
}
// Apply the seat effect once. Shrink sparse family evidence toward the
// pooled seat rates. Local direct meetings get a separate beta update.
inline StudioForecast studioForecast(const StudioBuilds& sides,unsigned stamp,int base,
                                      const std::vector<StudioResult>& rows) {
    StudioForecast out;
    const unsigned a=sides[0].family,b=sides[1].family;
    const bool ladder=stamp>=1797206400u && stamp<1798732800u;
    out.seasonal=stamp>=1796572800u && stamp<1798732800u;
    double logOdds=base<0?0.:std::log(std::clamp(base,10,990)/double(1000-std::clamp(base,10,990)));
    const double firstMean=std::log(48012./37485.),secondMean=std::log(46791./38379.);
    if(ladder) logOdds+=(firstMean-secondMean)*0.5;
    for(unsigned i=0;i<2;++i) {
        const auto& deck=sides[i];
        const auto& recipe=studioRecipes[deck.family];
        const auto& r=recipe.results;
        const int offset=i?3:0;
        const double mean=i?secondMean:firstMean;
        const double w=r[offset]+0.5*r[offset+1],l=r[offset+2]+0.5*r[offset+1];
        const double sign=i?-1.:1.;
        if(ladder && w+l>0) {
            const double p=1./(1.+std::exp(-mean));
            const double relative=std::log((w+160*p)/(l+160*(1-p)))-mean;
            logOdds+=sign*0.5*relative;
            ++out.matched;
        }
        if(a && b) {
            logOdds+=sign*(0.38*deck.access+0.18*deck.interaction);
            // Metagame representation estimates exposure, never a win label.
            if(out.seasonal && recipe.season>0)
                logOdds+=sign*std::min(0.06,0.015*std::log1p(double(recipe.season)));
        }
    }
    int direct=0;
    std::array<int,2> wins{},losses{};
    std::set<std::tuple<unsigned,unsigned,unsigned>> seen;
    for(const auto& row:rows) {
        if(row.time>=stamp || stamp-row.time<10 || stamp-row.time>90u*86400 ||
           !seen.emplace(row.time,row.first,row.second).second) continue;
        if((row.first==a && row.second==b) || (row.first==b && row.second==a)) {
            ++out.meetings;
            direct+=row.first==a?row.won:1-row.won;
            continue;
        }
        for(unsigned i=0;i<2;++i) {
            const unsigned id=sides[i].family;
            if(!id || (id!=row.first && id!=row.second) || row.first==row.second) continue;
            const bool won=id==row.first?row.won:!row.won;
            if(won) ++wins[i]; else ++losses[i];
            ++out.history;
        }
    }
    for(int i=0;i<2;++i)
        logOdds+=(i?-1:1)*0.5*std::log((wins[i]+12.)/(losses[i]+12.));
    const double prior=1./(1.+std::exp(-logOdds));
    out.score=std::clamp(int(std::lround(1000*(20*prior+direct)/(20+out.meetings))),10,990);
    return out;
}
inline void studioSaveOutcome(unsigned stamp,const StudioBuilds& decks,unsigned winner) {
    if(!stamp || !decks[0].family || !decks[1].family || winner>1) return;
    for(const auto& row:studioPastResults())
        if(std::abs(double(stamp)-row.time)<10 && row.first==decks[0].family && row.second==decks[1].family) return;
    std::ofstream file("studio/match-history-v2.tsv",std::ios::app);
    file<<stamp<<'\t'<<decks[0].family<<'\t'<<decks[1].family<<'\t'<<(winner==0)<<'\n';
}
}
