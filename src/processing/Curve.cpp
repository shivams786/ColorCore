#include "colorcore/processing/Curve.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <utility>

namespace colorcore::processing {
namespace {

[[nodiscard]] float clamp01(float value) noexcept
{
    return std::clamp(value, 0.0F, 1.0F);
}

[[nodiscard]] core::Error curveError(std::string message, std::string detail = {})
{
    return core::Error(core::ErrorCode::InvalidParameterError, std::move(message), std::move(detail));
}

} // namespace

Curve::Curve()
    : points_ { CurvePoint { 0.0F, 0.0F }, CurvePoint { 1.0F, 1.0F } }
{
}

Curve::Curve(std::vector<CurvePoint> points)
    : points_(std::move(points))
{
    sortPoints();
    if (points_.size() < 2U || points_.front().x != 0.0F || points_.back().x != 1.0F) {
        reset();
    }
}

const std::vector<CurvePoint>& Curve::points() const noexcept
{
    return points_;
}

bool Curve::isIdentity(float tolerance) const noexcept
{
    if (points_.size() != 2U) {
        return false;
    }

    return std::fabs(points_[0].x - 0.0F) <= tolerance
        && std::fabs(points_[0].y - 0.0F) <= tolerance
        && std::fabs(points_[1].x - 1.0F) <= tolerance
        && std::fabs(points_[1].y - 1.0F) <= tolerance;
}

float Curve::evaluate(float x) const
{
    const float clampedX = clamp01(x);
    if (clampedX <= points_.front().x) {
        return clamp01(points_.front().y);
    }
    if (clampedX >= points_.back().x) {
        return clamp01(points_.back().y);
    }

    const auto upper = std::ranges::upper_bound(points_, clampedX, {}, &CurvePoint::x);
    const std::size_t rightIndex = static_cast<std::size_t>(std::distance(points_.begin(), upper));
    const std::size_t leftIndex = rightIndex - 1U;

    const CurvePoint left = points_[leftIndex];
    const CurvePoint right = points_[rightIndex];
    const float h = right.x - left.x;
    const float t = (clampedX - left.x) / h;

    std::vector<float> tangents(points_.size(), 0.0F);
    std::vector<float> slopes(points_.size() - 1U, 0.0F);
    for (std::size_t index = 0; index + 1U < points_.size(); ++index) {
        slopes[index] = (points_[index + 1U].y - points_[index].y) / (points_[index + 1U].x - points_[index].x);
    }

    tangents.front() = slopes.front();
    tangents.back() = slopes.back();
    for (std::size_t index = 1; index + 1U < points_.size(); ++index) {
        if ((slopes[index - 1U] <= 0.0F && slopes[index] >= 0.0F) || (slopes[index - 1U] >= 0.0F && slopes[index] <= 0.0F)) {
            tangents[index] = 0.0F;
        } else {
            tangents[index] = (slopes[index - 1U] + slopes[index]) * 0.5F;
        }
    }

    for (std::size_t index = 0; index < slopes.size(); ++index) {
        if (slopes[index] == 0.0F) {
            tangents[index] = 0.0F;
            tangents[index + 1U] = 0.0F;
            continue;
        }

        const float a = tangents[index] / slopes[index];
        const float b = tangents[index + 1U] / slopes[index];
        const float magnitude = (a * a) + (b * b);
        if (magnitude > 9.0F) {
            const float scale = 3.0F / std::sqrt(magnitude);
            tangents[index] = scale * a * slopes[index];
            tangents[index + 1U] = scale * b * slopes[index];
        }
    }

    const float t2 = t * t;
    const float t3 = t2 * t;
    const float h00 = (2.0F * t3) - (3.0F * t2) + 1.0F;
    const float h10 = t3 - (2.0F * t2) + t;
    const float h01 = (-2.0F * t3) + (3.0F * t2);
    const float h11 = t3 - t2;
    return clamp01((h00 * left.y) + (h10 * h * tangents[leftIndex]) + (h01 * right.y) + (h11 * h * tangents[rightIndex]));
}

std::vector<float> Curve::generateLut(std::size_t entryCount) const
{
    std::vector<float> lut(entryCount, 0.0F);
    if (entryCount == 0U) {
        return lut;
    }

    if (entryCount == 1U) {
        lut[0] = evaluate(0.0F);
        return lut;
    }

    for (std::size_t index = 0; index < entryCount; ++index) {
        lut[index] = evaluate(static_cast<float>(index) / static_cast<float>(entryCount - 1U));
    }
    return lut;
}

std::optional<core::Error> Curve::addPoint(CurvePoint point)
{
    if (auto error = validatePointForInsert(point)) {
        return error;
    }

    points_.push_back(CurvePoint { clamp01(point.x), clamp01(point.y) });
    sortPoints();
    return std::nullopt;
}

std::optional<core::Error> Curve::movePoint(std::size_t index, CurvePoint point)
{
    if (auto error = validatePointForMove(index, point)) {
        return error;
    }

    if (index == 0U) {
        point.x = 0.0F;
    } else if (index + 1U == points_.size()) {
        point.x = 1.0F;
    }

    points_[index] = CurvePoint { clamp01(point.x), clamp01(point.y) };
    sortPoints();
    return std::nullopt;
}

std::optional<core::Error> Curve::removePoint(std::size_t index)
{
    if (index >= points_.size()) {
        return curveError("Curve point index is out of range.");
    }

    if (index == 0U || index + 1U == points_.size()) {
        return curveError("Curve endpoints cannot be removed.");
    }

    points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(index));
    return std::nullopt;
}

void Curve::reset()
{
    points_ = { CurvePoint { 0.0F, 0.0F }, CurvePoint { 1.0F, 1.0F } };
}

std::optional<core::Error> Curve::validatePointForInsert(CurvePoint point) const
{
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || point.x <= 0.0F || point.x >= 1.0F) {
        return curveError("Curve points must be finite and interior x values must be between 0 and 1.");
    }

    const auto duplicate = std::ranges::find_if(points_, [point](CurvePoint existing) {
        return std::fabs(existing.x - point.x) < 0.00001F;
    });
    if (duplicate != points_.end()) {
        return curveError("Curve points cannot share the same x coordinate.");
    }

    return std::nullopt;
}

std::optional<core::Error> Curve::validatePointForMove(std::size_t index, CurvePoint point) const
{
    if (index >= points_.size()) {
        return curveError("Curve point index is out of range.");
    }

    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return curveError("Curve points must be finite.");
    }

    if (index != 0U && index + 1U != points_.size()) {
        if (point.x <= points_[index - 1U].x || point.x >= points_[index + 1U].x) {
            return curveError("Curve points must remain ordered by x coordinate.");
        }
    }

    return std::nullopt;
}

void Curve::sortPoints()
{
    std::ranges::sort(points_, {}, &CurvePoint::x);
}

bool ColorCurves::isIdentity(float tolerance) const noexcept
{
    return master.isIdentity(tolerance)
        && red.isIdentity(tolerance)
        && green.isIdentity(tolerance)
        && blue.isIdentity(tolerance);
}

void ColorCurves::reset()
{
    master.reset();
    red.reset();
    green.reset();
    blue.reset();
}

Rgb applyColorCurves(Rgb color, const ColorCurves& curves)
{
    const float masterR = curves.master.evaluate(color.r);
    const float masterG = curves.master.evaluate(color.g);
    const float masterB = curves.master.evaluate(color.b);
    return Rgb {
        curves.red.evaluate(masterR),
        curves.green.evaluate(masterG),
        curves.blue.evaluate(masterB)
    };
}

} // namespace colorcore::processing
