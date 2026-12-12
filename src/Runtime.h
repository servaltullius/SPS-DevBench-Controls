// SPDX-License-Identifier: GPL-3.0
#pragma once
#include <SKSE/Version.h>
#include <array>
#include <algorithm>

namespace sps {
// Windows SE / AE with a matching SKSE and Address Library. New executable
// layouts require review even if SKSE accepts the address-independent DLL.
inline constexpr std::array runtimes{
    SKSE::RUNTIME_SSE_1_5_97,
    SKSE::RUNTIME_SSE_1_6_317, SKSE::RUNTIME_SSE_1_6_318,
    SKSE::RUNTIME_SSE_1_6_323, SKSE::RUNTIME_SSE_1_6_342,
    SKSE::RUNTIME_SSE_1_6_353, SKSE::RUNTIME_SSE_1_6_629,
    SKSE::RUNTIME_SSE_1_6_640, SKSE::RUNTIME_SSE_1_6_659,
    SKSE::RUNTIME_SSE_1_6_1130, SKSE::RUNTIME_SSE_1_6_1170,
    SKSE::RUNTIME_SSE_1_6_1179, SKSE::RUNTIME_SSE_1_7_99,
    SKSE::RUNTIME_SSE_1_7_104
};

constexpr bool supported(REL::Version version) noexcept {
    return std::ranges::find(runtimes,version)!=runtimes.end();
}
}
