#include "colorcore/processing/Curve.hpp"
#include "colorcore/processing/CurveHistory.hpp"

#include <gtest/gtest.h>

#include <cstddef>

TEST(CurveTests, IdentityCurveEvaluatesToInput)
{
    const colorcore::processing::Curve curve;

    EXPECT_NEAR(curve.evaluate(0.0F), 0.0F, 0.0001F);
    EXPECT_NEAR(curve.evaluate(0.25F), 0.25F, 0.0001F);
    EXPECT_NEAR(curve.evaluate(0.5F), 0.5F, 0.0001F);
    EXPECT_NEAR(curve.evaluate(1.0F), 1.0F, 0.0001F);
}

TEST(CurveTests, RejectsDuplicateXCoordinate)
{
    colorcore::processing::Curve curve;
    ASSERT_FALSE(curve.addPoint(colorcore::processing::CurvePoint { 0.5F, 0.4F }));

    const auto duplicate = curve.addPoint(colorcore::processing::CurvePoint { 0.5F, 0.6F });

    ASSERT_TRUE(duplicate);
    EXPECT_EQ(duplicate->code(), colorcore::core::ErrorCode::InvalidParameterError);
}

TEST(CurveTests, MovePreservesPointOrdering)
{
    colorcore::processing::Curve curve;
    ASSERT_FALSE(curve.addPoint(colorcore::processing::CurvePoint { 0.4F, 0.3F }));
    ASSERT_FALSE(curve.addPoint(colorcore::processing::CurvePoint { 0.7F, 0.8F }));

    const auto invalidMove = curve.movePoint(1U, colorcore::processing::CurvePoint { 0.8F, 0.5F });

    ASSERT_TRUE(invalidMove);
    EXPECT_EQ(invalidMove->code(), colorcore::core::ErrorCode::InvalidParameterError);
}

TEST(CurveTests, LutGenerationUsesRequestedSize)
{
    colorcore::processing::Curve curve;
    ASSERT_FALSE(curve.addPoint(colorcore::processing::CurvePoint { 0.5F, 0.75F }));

    const auto lut = curve.generateLut(256U);

    ASSERT_EQ(lut.size(), 256U);
    EXPECT_NEAR(lut.front(), 0.0F, 0.0001F);
    EXPECT_NEAR(lut.back(), 1.0F, 0.0001F);
}

TEST(CurveTests, ColorCurvesApplyMasterAndChannelCurves)
{
    colorcore::processing::ColorCurves curves;
    ASSERT_FALSE(curves.master.addPoint(colorcore::processing::CurvePoint { 0.5F, 0.6F }));
    ASSERT_FALSE(curves.red.addPoint(colorcore::processing::CurvePoint { 0.5F, 0.25F }));

    const auto output = colorcore::processing::applyColorCurves(
        colorcore::processing::Rgb { 0.5F, 0.5F, 0.5F },
        curves);

    EXPECT_NE(output.r, output.g);
}

TEST(CurveTests, CurveHistorySupportsUndoAndRedo)
{
    colorcore::processing::ColorCurves initial;
    colorcore::processing::CurveHistory history(initial);
    colorcore::processing::ColorCurves edited = initial;
    ASSERT_FALSE(edited.master.addPoint(colorcore::processing::CurvePoint { 0.5F, 0.75F }));

    history.commit(edited);

    ASSERT_TRUE(history.canUndo());
    EXPECT_TRUE(history.undo().isIdentity());
    ASSERT_TRUE(history.canRedo());
    EXPECT_FALSE(history.redo().isIdentity());
}
