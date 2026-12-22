#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
namespace ygo {
class StudioReplayClock {
	uint32_t remainder=0;
public:
	constexpr uint32_t tick(uint32_t wall, bool replay) {
		if(!replay) { remainder=0; return wall; }
		const auto n=uint64_t(wall)*7+remainder;
		remainder=uint32_t(n%10);
		return uint32_t(n/10);
	}
};
inline int StudioReplayScore(int lowerLP,int upperLP,int lowerMon,int upperMon,int lowerBack,int upperBack) {
	const double x=std::log((std::max(0,lowerLP)+500.0)/(std::max(0,upperLP)+500.0));
	return static_cast<int>(std::lround(500.0*(1+std::tanh(.63*x+.65*(lowerMon-upperMon)/3.0+.21*(lowerBack-upperBack)/4.0))));
}
}
