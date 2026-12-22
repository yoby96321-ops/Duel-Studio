#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
#include <vector>

namespace ygo::deckrule {
enum class IssueType { Size, Unknown, Pool, Placement, Copies };
struct Card {
	std::uint32_t code, group;
	int section, limit;
	bool known, allowed, extra_only;
};
struct Issue {
	IssueType type;
	int section;
	std::uint32_t code;
	int count, min, max;
};

// Physical Standard decks. Copy limits apply to all three sections combined.
inline std::vector<Issue> Check(const std::vector<Card>& cards) {
	constexpr std::array<int, 3> minima{40, 0, 0};
	constexpr std::array<int, 3> maxima{60, 15, 15};
	std::array<int, 3> sizes{};
	struct Count { int n = 0, limit = 3; std::uint32_t display = 0; };
	std::map<std::uint32_t, Count> copies;
	std::vector<Issue> detail, report;
	std::set<std::tuple<IssueType,int,std::uint32_t>> seen;
	auto add = [&](IssueType type, const Card& c) {
		if(seen.emplace(type, c.section, c.code).second)
			detail.push_back({type,c.section,c.code,0,0,0});
	};
	for(const auto& c : cards) {
		++sizes.at(c.section);
		if(!c.known) {
			add(IssueType::Unknown,c);
			continue;
		}
		if(!c.allowed) add(IssueType::Pool,c);
		if(c.section != 2 && (c.section == 1) != c.extra_only)
			add(IssueType::Placement,c);
		auto& cnt = copies[c.group];
		if(!cnt.n) cnt.display = c.code;
		++cnt.n;
		cnt.limit = std::min(cnt.limit,c.limit);
	}
	for(int section=0; section<3; ++section) {
		if(sizes[section] < minima[section] || sizes[section] > maxima[section])
			report.push_back({IssueType::Size,section,0,sizes[section],minima[section],maxima[section]});
	}
	report.insert(report.end(),detail.begin(),detail.end());
	for(const auto& pair : copies) {
		const auto& c = pair.second;
		if(c.n > c.limit)
			report.push_back({IssueType::Copies,-1,c.display,c.n,0,c.limit});
	}
	return report;
}
}
