#pragma once
#include <cstdint>
struct StudioGuideSummary {
    static constexpr uint32_t holdMs=10000;
    uint32_t started=0;
    bool visible=false, armed=false, skip=false, consumed=false;
    void show(uint32_t now) {
        if(!visible) { visible=true; started=now; }
    }
    void click(bool release,bool blank) {
        if(!visible || consumed) return;
        if(release) { skip=skip || (armed && blank); armed=false; }
        else armed=blank;
    }
    uint32_t seconds(uint32_t now) const {
        const uint32_t elapsed=visible ? now-started : 0;
        return elapsed>=holdMs ? 0 : (holdMs-elapsed+999)/1000;
    }
    bool advance(uint32_t now) {
        if(!visible || consumed || (!skip && now-started<holdMs)) return false;
        consumed=true;
        return true;
    }
};
