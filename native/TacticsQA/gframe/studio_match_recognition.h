#pragma once
#include "studio_match_model.h"
#include <initializer_list>

namespace ygo {
namespace studio_opening_recognition {
inline bool allowed(uint32_t id,std::initializer_list<uint32_t> ids) {
    return std::find(ids.begin(),ids.end(),id)!=ids.end();
}
inline bool neutral(uint32_t id) {
    return allowed(id,{14558127,23434538,10045474,97268402,59438930,73642296,27204311,94145021,42141493,87126721,84192580,12580477,83764718,53129443,18144506,58921041,15693423,84749824,41420027,70368879,35261759,25311006,35269904,24299458,14558128,46565218,5758500,98476659,2729965,31849106,83326048,78114463,43898403});
}
inline unsigned count(const std::vector<uint32_t>& cards,std::initializer_list<uint32_t> core) {
    return static_cast<unsigned>(std::count_if(cards.begin(),cards.end(),[&](unsigned id){return allowed(id,core);}));
}
inline unsigned diversity(const std::vector<uint32_t>& cards,std::initializer_list<uint32_t> core) {
    return static_cast<unsigned>(std::count_if(core.begin(),core.end(),[&](unsigned id){
        return std::find(cards.begin(),cards.end(),id)!=cards.end();
    }));
}
inline bool permitted(const std::vector<uint32_t>& cards,std::initializer_list<uint32_t> base,bool allowNeutral) {
    return std::all_of(cards.begin(),cards.end(),[&](unsigned id){return allowed(id,base) || (allowNeutral && neutral(id));});
}
}
inline std::optional<std::string_view> StudioOpeningRecognizeDeck(const StudioOpeningDeck& deck) {
    using namespace studio_opening_recognition;
    // Deliberately scoped to reviewed recipe families. A lone signature or an extra-deck boss
    // does not recognize a core, and any unreviewed tech/secondary engine abstains.
    if(deck[0].size()<40 || deck[0].size()>60 || deck[1].size()>15 || deck[2].size()>15)
        return {};
    const bool elfnote=
        count(deck[0],{56651978,13597785,59581480,85976588,12375297,64491754,24092792,50590801,58809685,90880453})>=14 &&
        diversity(deck[0],{56651978,13597785,59581480,85976588,12375297,64491754})>=4 &&
        count(deck[0],{56651978,85976588,64491754})>=5 &&
        count(deck[1],{5559570,42302563})>=2 &&
        permitted(deck[0],{10045474,12375297,12580477,13597785,14558127,15693423,18144506,23434538,24092792,27204311,42141493,50590801,53129443,56651978,58809685,58921041,59438930,59581480,64491754,73642296,75878039,83764718,84192580,84749824,85976588,87126721,90880453,94145021,97268402},true) && permitted(deck[1],{5041348,5559570,42302563,50091196,50954680,60465049,82044279,84815190,96633955},false) &&
        permitted(deck[2],{10045474,12375297,12580477,13597785,14558127,15693423,18144506,23434538,24092792,27204311,42141493,50590801,53129443,56651978,58809685,58921041,59438930,59581480,64491754,73642296,75878039,83764718,84192580,84749824,85976588,87126721,90880453,94145021,97268402},true);
    const bool sky=
        count(deck[0],{26077387,37351133,20357457,52340444,63166095,9726840})>=5 &&
        count(deck[0],{26077387,37351133})>=2 &&
        diversity(deck[0],{25955749,63166095,99550630,52340444,98338152,24010609,97616504,50005218,34433770,51227866,9726840})>=4 &&
        count(deck[1],{8491308,63288573,90673288,76072561,25072579,75147529,98462037,63013339,56741506})>=5 &&
        diversity(deck[1],{8491308,63288573,90673288,76072561,25072579,75147529,98462037,63013339,56741506})>=3 &&
        permitted(deck[0],{9726840,9742784,10045474,14558127,20357457,23434538,24010609,25955749,26077387,27204311,32807846,34433770,35726888,37351133,41420027,43898403,50005218,51227866,52340444,59438930,63166095,70368879,73594093,73642296,84749824,94145021,97268402,97616504,98338152,99550630},true) && permitted(deck[1],{2857636,5821478,8491308,25072579,38342335,41999284,42110604,56741506,61665245,63013339,63288573,75147529,76072561,90673288,98462037},false) &&
        permitted(deck[2],{9726840,9742784,10045474,14558127,20357457,23434538,24010609,25955749,26077387,27204311,32807846,34433770,35726888,37351133,41420027,43898403,50005218,51227866,52340444,59438930,63166095,70368879,73594093,73642296,84749824,94145021,97268402,97616504,98338152,99550630},true);
    if(elfnote==sky) return {};
    return elfnote ? std::string_view("elfnote") : std::string_view("sky striker");
}
}
