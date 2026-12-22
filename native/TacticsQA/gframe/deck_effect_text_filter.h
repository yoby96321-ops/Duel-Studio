#pragma once
#include <cstdint>
#include <string_view>

namespace ygo {
// "Special Summon" is checkbox 1120, index 20. Match the actual effect
// shown in the card info panel, not a card's name, type or category tag.
constexpr bool MatchesDeckEffectFilter(std::uint64_t selected, std::uint64_t tags, std::wstring_view effect) {
    constexpr std::uint64_t special_summon = 1ull << 20;
    return !selected || (tags & selected & ~special_summon)
           || ((selected & special_summon) && effect.find(L"\u7279\u6B8A\u53EC\u559A") != std::wstring_view::npos);
}
}
