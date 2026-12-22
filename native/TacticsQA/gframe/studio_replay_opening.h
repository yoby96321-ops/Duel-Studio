#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <optional>
struct StudioReplayOpening {
 int value = -1; // Score for original participant 0, in per mille
 std::array<std::wstring,2> names;
 std::array<std::wstring,2> axes;
};
#if defined(_WIN32)
namespace StudioReplayLocal {
void Save(const std::vector<uint8_t>& bytes,const StudioReplayOpening& snap);
std::optional<StudioReplayOpening> Load(const std::vector<uint8_t>& bytes);
}
#endif
