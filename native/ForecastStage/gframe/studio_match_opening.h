#pragma once
#include <algorithm>
#include "studio_forecast.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <array>
#include <mutex>
#include <string>

namespace ygo {
enum StudioOpeningMissing {
    StudioOpeningNoData=-1, StudioOpeningFormat=-2, StudioOpeningScope=-3,
    StudioOpeningUnregistered=-4, StudioOpeningUnsupported=-5, StudioOpeningModelError=-6,
    StudioOpeningTopUnknown=-7, StudioOpeningBottomUnknown=-8, StudioOpeningBothUnknown=-9,
    StudioOpeningYubel=-10, StudioOpeningMalissHybrid=-11, StudioOpeningYubelAndMaliss=-12
};
struct StudioOpeningFrame {
    int below=0,above=0;
    double filledBelow=0,filledAbove=0,dock=0;
};
inline double StudioOpeningEase(double t) {
    t=std::clamp(t,0.0,1.0);
    return t*t*(3.0-2.0*t);
}
inline StudioOpeningFrame StudioOpeningAnimation(int permille, uint32_t elapsed) {
    const auto split=std::clamp(permille,0,1000)/1000.0;
    const int finalBelow=std::clamp(permille,0,1000);
    const auto fill=StudioOpeningEase(elapsed/1250.0);
    return {int(std::round(finalBelow*fill)),int(std::round((1000-finalBelow)*fill)),
        split*fill,(1.0-split)*fill,StudioOpeningEase((static_cast<double>(elapsed)-1725.0)/850.0)};
}

class StudioOpeningState {
    // Only the local validated pre-match host may publish a complementary score.
    static constexpr unsigned none=0xffffu;
    std::mutex pendingMutex;
    uint64_t queued=none;
    std::array<std::wstring,2> pendingEvidence, evidence, pendingNames, names, pendingStats, stats;
    StudioBuilds nextBuilds{}, builds{};
    int value=-1, pendingPrior=-1, prior=-1;
    bool pendingProxy=false, proxy=false;
    uint32_t shownAt=0;
    bool shown=false;
public:
    void publish(int p,std::array<std::wstring,2> axes={},std::array<std::wstring,2> orderedNames={}, std::array<std::wstring,2> composition={},int fallback=-1,bool construction=false,StudioBuilds pair={}) {
        std::lock_guard<std::mutex> lock(pendingMutex);
        const auto packed=p>=0 && p<=1000 ? static_cast<unsigned>(p) :
            (p>=StudioOpeningYubelAndMaliss && p<=StudioOpeningNoData ? 65536u+p : none);
        nextBuilds=pair;
        pendingProxy=construction;
        pendingPrior=fallback;
        pendingEvidence=std::move(axes);
        pendingNames=std::move(orderedNames);
        pendingStats=std::move(composition);
        queued=((queued>>16)+1u)*65536u+packed;
    }
    bool import(uint64_t& last) {
        std::lock_guard<std::mutex> lock(pendingMutex);
        const auto snap=queued;
        if(snap==last) return false;
        last=snap;
        builds=nextBuilds;
        proxy=pendingProxy;
        prior=pendingPrior;
        evidence=pendingEvidence;
        names=pendingNames;
        stats=pendingStats;
        const auto n=static_cast<unsigned>(snap&0xffffu);
        value=n<=1000 ? int(n) : (n>=65536u+StudioOpeningYubelAndMaliss ? int(n)-65536 : -1);
        shown=false;
        return true;
    }
    const StudioBuilds& deckBuilds() const {return builds;}
    void clearDisplay() { builds={}; prior=value=-1; shown=false; evidence={}; names={}; stats={}; }
    const auto& axes() const { return evidence; }
    const auto& orderedNames() const { return names; }
    const auto& compositions() const { return stats; }
    bool constructionPrior() const { return proxy; }
    int familyPrior() const { return prior; }
    int score() const { return value; }
    uint32_t elapsed(uint32_t now) {
        if(!shown) { shownAt=now; shown=true; }
        return now-shownAt;
    }
};
inline StudioOpeningState studioOpeningMatch;
inline std::atomic<bool> studioOpeningPublicConsent{false};
inline std::atomic<unsigned> studioOpeningBuiltinBots{0};
// Read and written on the UI/client side while holding the game's GUI lock.
inline bool studioOpeningObserverPerspective=true;
inline int studioOpeningRoomReason=StudioOpeningNoData;
}
