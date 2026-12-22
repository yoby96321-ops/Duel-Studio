#pragma once
#include "studio_match_recognition.h"
#include <set>
#include <tuple>

namespace ygo {
struct StudioSeriesCard {
    uint32_t id=0, canonical=0;
    std::vector<uint16_t> setcodes;
};
using StudioSeriesDeck=std::array<std::vector<StudioSeriesCard>,3>;
enum StudioSeries : uint16_t {
    StudioNone=0, StudioToon=0x62, StudioBlueEyes=0xdd, StudioStriker=0x115, StudioUnchained=0x130,
    StudioIgnister=0x135, StudioSacredBeasts=0x145, StudioVanquishSoul=0x196,
    StudioYubelSeries=0x19d, StudioVoicelessVoice=0x19e, StudioTenpai=0x1a1, StudioFiendsmith=0x1a8,
    StudioPrimite=0x1b0, StudioRyzeal=0x1b6, StudioMaliss=0x1b9, StudioMitsurugi=0x1bd,
    StudioYummy=0x1c1, StudioK9=0x1c4, StudioPowerPatron=0x1c6, StudioRadiantTyphoon=0x1c9,
    StudioKewlTune=0x1ce, StudioElfnote=0x1d0, StudioArsMagna=0x1dd
};
inline std::vector<uint16_t> StudioSeriesTags(const StudioSeriesCard& card) {
    using studio_opening_recognition::allowed;
    using studio_opening_recognition::neutral;
    const auto id=card.canonical ? card.canonical : card.id;
    if(neutral(id)) return {};
    std::vector<uint16_t> out;
    const auto add=[&](uint16_t tag){ if(tag && std::find(out.begin(),out.end(),tag)==out.end()) out.push_back(tag); };
    for(const auto raw:card.setcodes) {
        const uint16_t parent=raw & 0x0fffu;
        if(parent==StudioPowerPatron && id==12375297) continue; // Elfnote-named bridge by itself is not a second engine.
        if(parent==StudioBlueEyes && allowed(id,{53183600,71808988})) continue; // Toon variants are not Blue-Eyes route anchors.
        add(parent);
    }
    if(allowed(id,{8240199,17947697,24382602,42097666,80326401,40908371,17725109,43219114,62089826,71143015}))
        add(StudioBlueEyes);
    if(allowed(id,{24215921,62318994,65261141,93729896})) add(StudioYubelSeries);
    if(id==28803166) add(StudioFiendsmith);
    return out;
}
struct StudioSeriesAxis {
    uint16_t tag=0;
    unsigned copies=0, distinct=0, extra=0;
    bool independent=false;
};
struct StudioSeriesAnalysis {
    std::vector<StudioSeriesAxis> axes;
    std::optional<std::string_view> key;
    bool complete=false;
};

// A clear single engine can supply a softer prior when a custom list
// does not match one of the strictly verified tournament recipes.
inline std::optional<std::string_view> StudioFamilyKey(const StudioSeriesAnalysis& profile) {
    if(profile.key) return profile.key;
    if(!profile.complete) return {};
    unsigned tag=0;
    for(const auto& axis:profile.axes) if(axis.independent) {
        if(tag || axis.copies<5 || axis.distinct<3) return {};
        tag=axis.tag;
    }
    switch(tag) {
        case StudioStriker: return "sky striker";
        case StudioElfnote: return "elfnote";
        case StudioMaliss: return "maliss";
        case StudioToon: return "toon";
        case StudioTenpai: return "tenpai dragon";
        case StudioVoicelessVoice: return "voiceless voice";
        case StudioSacredBeasts: return "sacred beasts";
        case StudioYummy: return "yummy";
        case StudioKewlTune: return "kewl tune";
        case StudioPowerPatron: return "power patron";
        case 0x4: return "amazoness";
        default: return {};
    }
}
inline int StudioFamilyPrior(const StudioSeriesAnalysis& a,const StudioSeriesAnalysis& b,int day) {
    const auto left=StudioFamilyKey(a),right=StudioFamilyKey(b);
    if(!left || !right) return -1;
    StudioOpeningFrozenModel model;
    if(!model.load("studio/opening-match-v21.tsv")) return -1;
    auto p=model.probability(*left,*right,day);
    if(!p) return -1;
    const double weight=a.key && b.key ? 0.7 : 0.45;
    return 500+int(std::lround((*p-0.5)*1000*weight));
}
struct StudioOpeningComposition {
    unsigned total=0, tagged=0;
    int chance=-1;
};
inline StudioOpeningComposition StudioDescribeOpening(const StudioSeriesDeck& deck,
        const StudioSeriesAnalysis& profile,unsigned hand=5) {
    if(!profile.complete || !hand || hand>deck[0].size()) return {};
    std::set<uint16_t> active;
    for(const auto& axis:profile.axes) if(axis.independent) active.insert(axis.tag);
    StudioOpeningComposition out;
    out.total=static_cast<unsigned>(deck[0].size());
    for(const auto& card:deck[0]) {
        const auto tags=StudioSeriesTags(card);
        if(std::any_of(tags.begin(),tags.end(),[&](uint16_t t){return active.count(t)!=0;})) ++out.tagged;
    }
    double miss=1.;
    for(unsigned drawn=0;drawn<hand;++drawn) {
        if(drawn>=out.total-out.tagged) { miss=0.; break; }
        miss*=double(out.total-out.tagged-drawn)/(out.total-drawn);
    }
    out.chance=static_cast<int>((1.-miss)*1000.+.5);
    return out;
}

// Low-confidence fallback: compare the probability of drawing a
// series card and a common interruption in the opening hand. These are
// availability proxies, so cap the adjustment to eight percentage points.
inline int StudioConstructionPrior(const StudioSeriesDeck& a,const StudioSeriesAnalysis& pa,
        const StudioSeriesDeck& b,const StudioSeriesAnalysis& pb,unsigned hand=5) {
    const auto left=StudioDescribeOpening(a,pa,hand),right=StudioDescribeOpening(b,pb,hand);
    if(!left.tagged || !right.tagged) return -1;
    auto interaction=[hand](const StudioSeriesDeck& deck) {
        unsigned n=0;
        for(const auto& card:deck[0]) {
            if(studio_opening_recognition::allowed(card.canonical?card.canonical:card.id,
                {14558127,14558128,73642296,38814750,97268402,10045474,52038441,59438930,94145021})) ++n;
        }
        double miss=1;
        for(unsigned i=0;i<hand;++i) {
            const unsigned remaining=unsigned(deck[0].size())-i;
            if(n>=remaining) return 1.;
            miss*=double(remaining-n)/remaining;
        }
        return 1.-miss;
    };
    const double diff=0.12*(left.chance-right.chance)+80.*(interaction(a)-interaction(b));
    return 500+std::clamp(int(std::lround(diff)),-80,80);
}
inline StudioSeriesAnalysis StudioAnalyzeSeries(const StudioSeriesDeck& deck,const StudioOpeningDeck& ids) {
    using namespace studio_opening_recognition;
    StudioSeriesAnalysis out;
    out.complete=deck[0].size()>=40 &&
        deck[0].size()==ids[0].size() && deck[1].size()==ids[1].size() && deck[2].size()==ids[2].size() &&
        std::all_of(deck[0].begin(),deck[0].end(),[](const StudioSeriesCard& c){return c.id!=0;});
    struct Seen { unsigned n=0; std::set<uint32_t> ids; };
    struct Evidence { Seen main,extra; };
    std::map<uint16_t,Evidence> families;
    for(unsigned z=0;z<2;++z) {
        for(const auto& card:deck[z]) {
            const auto id=card.canonical ? card.canonical : card.id;
            for(auto tag:StudioSeriesTags(card)) {
                auto& seen=z ? families[tag].extra : families[tag].main;
                ++seen.n;
                seen.ids.insert(id);
            }
        }
    }
    std::vector<uint16_t> order;
    for(const auto& f:families)
        if(f.second.main.ids.size()>=2 && f.second.main.n>=2 &&
           (f.second.main.n>=3 || !f.second.extra.ids.empty()))
            order.push_back(f.first);
    std::sort(order.begin(),order.end(),[&](uint16_t x,uint16_t y) {
        const auto priority=[&](uint16_t k) {
            const auto& f=families[k];
            return std::make_tuple(f.main.n,f.main.ids.size(),f.extra.ids.size(),
                k==StudioElfnote || k==StudioBlueEyes || k==StudioMaliss || k==StudioYubelSeries || k==StudioStriker);
        };
        return priority(x)==priority(y) ? x<y : priority(x)>priority(y);
    });
    std::set<uint32_t> covered;
    for(auto t:order) {
        const auto& f=families[t];
        const bool independent=std::count_if(f.main.ids.begin(),f.main.ids.end(),
            [&](uint32_t i){return covered.count(i)==0;})>=2;
        out.axes.push_back({t,f.main.n,static_cast<unsigned>(f.main.ids.size()),f.extra.n,independent});
        if(independent) covered.insert(f.main.ids.begin(),f.main.ids.end());
    }
    const auto exactAxes=[&](std::initializer_list<uint16_t> want) {
        unsigned nunique=0;
        for(const auto& a:out.axes) if(a.independent) {
            ++nunique;
            if(std::find(want.begin(),want.end(),a.tag)==want.end()) return false;
        }
        return nunique==want.size();
    };
    const auto main=[&](uint16_t tag){const auto found=families.find(tag);return found==families.end() ? 0u : found->second.main.n;};
    const auto distinct=[&](uint16_t tag){const auto f=families.find(tag);return f==families.end() ? 0u : unsigned(f->second.main.ids.size());};
    const auto check=[&](unsigned z,std::initializer_list<uint16_t> axes,std::initializer_list<uint32_t> add,bool staples) {
        return std::all_of(deck[z].begin(),deck[z].end(),[&](const StudioSeriesCard& card) {
            const auto id=card.canonical ? card.canonical : card.id;
            if(allowed(id,add) || (staples && neutral(id))) return true;
            const auto tags=StudioSeriesTags(card);
            return std::any_of(tags.begin(),tags.end(),[&](uint16_t tag){return std::find(axes.begin(),axes.end(),tag)!=axes.end();});
        });
    };
    if(!out.complete || deck[0].size()>60 || deck[1].size()>15 || deck[2].size()>15) return out;
    if(exactAxes({StudioElfnote}) || exactAxes({StudioStriker})) out.key=StudioOpeningRecognizeDeck(ids);
    if(exactAxes({StudioMaliss}) && main(StudioMaliss)>=9 && distinct(StudioMaliss)>=4 &&
       count(ids[0],{32061192,69272449,96676583,20938824,68337209,68337210})>=6 &&
       count(ids[1],{21848500,95454996})>=1 &&
       check(0,{StudioMaliss},{75500286,57160136,65681983,40366667,6325660,18789533,74652966,1475311},true) &&
       check(1,{StudioMaliss},{98978921,30342076,24842059,52698008,37458564,9763474,29301450,46947713,61245672,86066372,64211118,92422871,9940036,88093706,59859086},false) &&
       check(2,{StudioMaliss},{75500286,57160136,65681983,40366667,6325660,34267821,38817295,43262273,54693926},true))
        out.key="maliss";
    // The mixed key requires actual monsters and spell starters, not three copies of Vision.
    if(exactAxes({StudioRadiantTyphoon,StudioStriker}) && main(StudioStriker)>=7 && distinct(StudioStriker)>=4 &&
       main(StudioRadiantTyphoon)>=5 && distinct(StudioRadiantTyphoon)>=3 &&
       count(ids[0],{26077387,37351133})>=2 && count(ids[0],{63166095,9726840})>=2 &&
       count(ids[0],{80538047,54143349,16922142,27755794,53927851,85315450})>=2 &&
       count(ids[0],{67115133,20508881})>=2 &&
       diversity(ids[1],{8491308,63288573,90673288,76072561,25072579,75147529,98462037,63013339,56741506})>=3 &&
       check(0,{StudioRadiantTyphoon,StudioStriker},{32807846,5318639,98829635},true) &&
       check(1,{StudioRadiantTyphoon,StudioStriker},{2857636,38342335,29301450,61665245,41999284,5821478,42110604},false) &&
       check(2,{StudioRadiantTyphoon,StudioStriker},{5318639,98829635,54693926},true))
        out.key="radiant typhoon sky striker";
    if(exactAxes({StudioPrimite,StudioBlueEyes}) && main(StudioBlueEyes)>=8 && distinct(StudioBlueEyes)>=4 &&
       main(StudioPrimite)>=5 && distinct(StudioPrimite)>=3 &&
       count(ids[0],{56506740})>=1 && count(ids[0],{63198739})>=1 &&
       count(ids[0],{17947697,8240199,80326401})>=4 && count(ids[1],{59822133,89604813})>=1 &&
       check(0,{StudioPrimite},{89631133,89631134,89631135,89631136,89631137,89631138,89631139,89631140,89631141,89631142,89631143,89631144,89631145,89631146,89631147,89631148,8240199,17947697,17725109,24382602,43219114,62089826,71143015,80326401,30576089,65681983},true) &&
       check(1,{StudioPrimite,StudioBlueEyes},{10515412,15982593,24361622,33698022,40908371,42097666,43321985,94259633},false) &&
       check(2,{StudioPrimite},{54693926,65681983},true))
        out.key="primite blue-eyes";
    return out;
}
}
