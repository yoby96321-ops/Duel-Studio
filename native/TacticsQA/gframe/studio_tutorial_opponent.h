#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
namespace ygo {
inline uint32_t StudioTutorialRead32(const uint8_t* p) {
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
inline std::vector<uint8_t> StudioTutorialInt(uint32_t n) {
    return {uint8_t(n),uint8_t(n>>8),uint8_t(n>>16),uint8_t(n>>24)};
}
inline std::vector<uint8_t> StudioTutorialOpponentResponse(unsigned msg,const uint8_t* data,size_t n) {
    if(!n || data[0]!=1) return {};
    size_t off=1;
    auto entries=[&](unsigned width) -> int {
        if(off>n || n-off<4) return -1;
        const auto count=StudioTutorialRead32(data+off);
        off+=4;
        if(count>(n-off)/width) return -1;
        off+=count*width;
        return static_cast<int>(count);
    };
    switch(msg) {
    case 11: // select idle: opponent enters battle or ends; never decides for the learner
        for(unsigned width:{10u,10u,7u,10u,10u,19u}) if(entries(width)<0) return {};
        if(n-off<3) return {};
        if(data[off]) return StudioTutorialInt(6);
        if(data[off+1]) return StudioTutorialInt(7);
        return {};
    case 10: { // select battle
        if(entries(19)<0) return {};
        const auto canAttack=entries(8);
        if(canAttack<0 || n-off<2) return {};
        if(canAttack) return StudioTutorialInt(1);
        if(data[off+1]) return StudioTutorialInt(3);
        if(data[off]) return StudioTutorialInt(2);
        return {};
    }
    case 15: { // select card: opponent uses first legal attack target
        if(n<14) return {};
        const auto min=StudioTutorialRead32(data+2);
        const auto max=StudioTutorialRead32(data+6);
        const auto count=StudioTutorialRead32(data+10);
        if(min!=1 || max!=1 || !count || count>(n-14)/14) return {};
        return {2,0,0,0,1,0,0,0,0}; // byte index format, count 1, first candidate
    }
    case 13: return StudioTutorialInt(1); // forced tutorial opponent confirmation
    default: return {};
    }
}
}
