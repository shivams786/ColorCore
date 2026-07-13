#pragma once

#include "colorcore/diagnostics/CpuFeatures.hpp"

#include <string>

namespace colorcore::diagnostics {

struct HardwareInfo final {
    std::string operatingSystem;
    std::string compiler;
    std::string cpuBrand;
    unsigned int logicalCoreCount = 0;
    CpuFeatures cpuFeatures{false, false};
};

struct DependencyVersions final {
    std::string opencv;
    std::string ffmpeg;
};

[[nodiscard]] HardwareInfo collectHardwareInfo() noexcept;
[[nodiscard]] DependencyVersions collectDependencyVersions();

} // namespace colorcore::diagnostics
