#pragma once
#include <array>
#include <atomic>
#include <bitset>
#include "studio_momentum.h"

namespace ygo {
struct StudioDuelLiveCounters {
    // The duel packet thread owns seenInChain; the render thread reads the atomics.
    std::bitset<256> seenInChain;
    std::array<std::atomic<int>,2> negated{}, stops{};
    std::atomic<int> normal{0}, special{0};
    std::atomic<int> result{-1}; // engine seat 0/1, 2 draw; independent of replay viewpoint
    void finish(unsigned engineWinner) {
        if(engineWinner<=2) result.store(static_cast<int>(engineWinner));
    }
    int finishedLowerPermille(unsigned engineLower) const {
        const auto winner=result.load();
        if(winner==2) return 500;
        if(winner<0 || engineLower>1) return -1;
        return unsigned(winner)==engineLower?1000:0;
    }
    void reset() {
        studioMomentum.reset();
        result.store(-1);
        seenInChain.reset();
        for(auto& n:negated) n.store(0);
        for(auto& n:stops) n.store(0);
        beginTurn();
    }
    void beginTurn() { normal.store(0); special.store(0); seenInChain.reset(); }
    void endChain() { seenInChain.reset(); }
    void addNegated(unsigned link,unsigned side,int value=10) {
        if(!link || link>=seenInChain.size() || side>=2 || seenInChain.test(link)) return;
        seenInChain.set(link); negated[side].fetch_add(1);
        stops[side].fetch_add(value);
    }
};
inline StudioDuelLiveCounters studioDuelLiveCounters;
inline std::atomic<bool> studioSingleNoOpponent{true};
}
