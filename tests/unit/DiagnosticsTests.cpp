#include "colorcore/diagnostics/HardwareInfo.hpp"

#include <gtest/gtest.h>

TEST(DiagnosticsTests, CollectsHardwareSummary) {
    const auto info = colorcore::diagnostics::collectHardwareInfo();

    EXPECT_FALSE(info.operatingSystem.empty());
    EXPECT_FALSE(info.compiler.empty());
    EXPECT_FALSE(info.cpuBrand.empty());
}

TEST(DiagnosticsTests, ReportsDependencyVersions) {
    const auto versions = colorcore::diagnostics::collectDependencyVersions();

    EXPECT_FALSE(versions.opencv.empty());
    EXPECT_FALSE(versions.ffmpeg.empty());
}
