#pragma once
#include <ctime>
// fmt 12 removes fmt::localtime; use the platform's reentrant operation.
namespace epro {
inline std::tm series_localtime(std::time_t t) {
    std::tm result{};
#ifdef _WIN32
    ::localtime_s(&result, &t);
#else
    ::localtime_r(&t, &result);
#endif
    return result;
}
}