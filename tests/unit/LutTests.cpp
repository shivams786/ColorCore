#include "colorcore/processing/Lut.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(LutTests, ParsesIdentity1D)
{
    const std::string text = R"(
TITLE "identity"
LUT_1D_SIZE 2
0.0 0.0 0.0
1.0 1.0 1.0
)";

    const auto result = colorcore::processing::parseCubeLut(text);

    ASSERT_TRUE(result) << result.error().message();
    EXPECT_EQ(result.value().kind(), colorcore::processing::LutKind::Lut1D);
    const auto output = result.value().apply(colorcore::processing::Rgb { 0.25F, 0.5F, 0.75F }, 1.0F);
    EXPECT_NEAR(output.r, 0.25F, 0.0001F);
    EXPECT_NEAR(output.g, 0.5F, 0.0001F);
    EXPECT_NEAR(output.b, 0.75F, 0.0001F);
}

TEST(LutTests, LutStrengthInterpolatesWithInput)
{
    const std::string text = R"(
LUT_1D_SIZE 2
1.0 1.0 1.0
0.0 0.0 0.0
)";

    const auto result = colorcore::processing::parseCubeLut(text);

    ASSERT_TRUE(result) << result.error().message();
    const auto output = result.value().apply(colorcore::processing::Rgb { 0.0F, 0.0F, 0.0F }, 0.5F);
    EXPECT_NEAR(output.r, 0.5F, 0.0001F);
}

TEST(LutTests, ParsesIdentity3D)
{
    const std::string text = R"(
LUT_3D_SIZE 2
0 0 0
0 0 1
0 1 0
0 1 1
1 0 0
1 0 1
1 1 0
1 1 1
)";

    const auto result = colorcore::processing::parseCubeLut(text);

    ASSERT_TRUE(result) << result.error().message();
    EXPECT_EQ(result.value().kind(), colorcore::processing::LutKind::Lut3D);
    const auto output = result.value().apply(colorcore::processing::Rgb { 0.25F, 0.5F, 0.75F }, 1.0F);
    EXPECT_NEAR(output.r, 0.25F, 0.0001F);
    EXPECT_NEAR(output.g, 0.5F, 0.0001F);
    EXPECT_NEAR(output.b, 0.75F, 0.0001F);
}

TEST(LutTests, RejectsIncompleteData)
{
    const std::string text = R"(
LUT_1D_SIZE 3
0 0 0
1 1 1
)";

    const auto result = colorcore::processing::parseCubeLut(text);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::LutParseError);
}

TEST(LutTests, RejectsMalformedDirective)
{
    const std::string text = R"(
BAD_DIRECTIVE nope
)";

    const auto result = colorcore::processing::parseCubeLut(text);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::LutParseError);
}

TEST(LutTests, SupportsNonDefaultDomain)
{
    const std::string text = R"(
DOMAIN_MIN -1 -1 -1
DOMAIN_MAX 1 1 1
LUT_1D_SIZE 2
0 0 0
1 1 1
)";

    const auto result = colorcore::processing::parseCubeLut(text);

    ASSERT_TRUE(result) << result.error().message();
    const auto output = result.value().apply(colorcore::processing::Rgb { 0.0F, 0.0F, 0.0F }, 1.0F);
    EXPECT_NEAR(output.r, 0.5F, 0.0001F);
}
