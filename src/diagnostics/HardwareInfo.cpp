#include "colorcore/diagnostics/HardwareInfo.hpp"

#include <opencv2/core/version.hpp>

#ifndef __STDC_CONSTANT_MACROS
#define __STDC_CONSTANT_MACROS
#endif

extern "C" {
#include <libavutil/avutil.h>
}

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__GNUC__) || defined(__clang__)
#include <cpuid.h>
#endif

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <thread>

namespace colorcore::diagnostics {
namespace {

[[nodiscard]] std::string operatingSystemName() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#elif defined(__unix__)
    return "Unix";
#else
    return "Unknown";
#endif
}

[[nodiscard]] std::string compilerName() {
#if defined(__clang__)
    return "Clang " + std::string(__clang_version__);
#elif defined(__GNUC__)
    return "GCC " + std::string(__VERSION__);
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_VER);
#else
    return "Unknown";
#endif
}

[[nodiscard]] std::array<unsigned int, 4> cpuid(unsigned int leaf) noexcept {
    std::array<unsigned int, 4> values{};
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    std::array<int, 4> raw{};
    __cpuid(raw.data(), static_cast<int>(leaf));
    values[0] = static_cast<unsigned int>(raw[0]);
    values[1] = static_cast<unsigned int>(raw[1]);
    values[2] = static_cast<unsigned int>(raw[2]);
    values[3] = static_cast<unsigned int>(raw[3]);
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    __cpuid(leaf, values[0], values[1], values[2], values[3]);
#else
    (void)leaf;
#endif
    return values;
}

[[nodiscard]] std::string cpuBrandString() {
#if (defined(_MSC_VER) || defined(__GNUC__) || defined(__clang__)) &&                                                  \
    (defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__))
    const auto maximumExtendedLeaf = cpuid(0x80000000U)[0];
    if (maximumExtendedLeaf < 0x80000004U) {
        return "Unknown";
    }

    std::array<char, 49> brand{};
    for (unsigned int leaf = 0; leaf < 3U; ++leaf) {
        const auto values = cpuid(0x80000002U + leaf);
        std::memcpy(brand.data() + (leaf * 16U), values.data(), 16U);
    }

    std::string text(brand.data());
    const auto first = text.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "Unknown";
    }
    const auto last = text.find_last_not_of(' ');
    return text.substr(first, (last - first) + 1U);
#else
    return "Unknown";
#endif
}

} // namespace

HardwareInfo collectHardwareInfo() noexcept {
    HardwareInfo info;
    try {
        info.operatingSystem = operatingSystemName();
        info.compiler = compilerName();
        info.cpuBrand = cpuBrandString();
        info.logicalCoreCount = std::thread::hardware_concurrency();
        info.cpuFeatures = detectCpuFeatures();
    } catch (...) {
        info.operatingSystem = "Unknown";
        info.compiler = "Unknown";
        info.cpuBrand = "Unknown";
        info.logicalCoreCount = 0;
        info.cpuFeatures = CpuFeatures(false, false);
    }
    return info;
}

DependencyVersions collectDependencyVersions() {
    return DependencyVersions{CV_VERSION, av_version_info()};
}

} // namespace colorcore::diagnostics
