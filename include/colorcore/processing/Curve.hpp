#pragma once

#include "colorcore/core/Error.hpp"
#include "colorcore/processing/Rgb.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace colorcore::processing {

struct CurvePoint final {
    float x = 0.0F;
    float y = 0.0F;
};

class Curve final {
public:
    Curve();
    explicit Curve(std::vector<CurvePoint> points);

    [[nodiscard]] const std::vector<CurvePoint>& points() const noexcept;
    [[nodiscard]] bool isIdentity(float tolerance = 0.00001F) const noexcept;
    [[nodiscard]] float evaluate(float x) const;
    [[nodiscard]] std::vector<float> generateLut(std::size_t entryCount) const;

    [[nodiscard]] std::optional<core::Error> addPoint(CurvePoint point);
    [[nodiscard]] std::optional<core::Error> movePoint(std::size_t index, CurvePoint point);
    [[nodiscard]] std::optional<core::Error> removePoint(std::size_t index);
    void reset();

private:
    [[nodiscard]] std::optional<core::Error> validatePointForInsert(CurvePoint point) const;
    [[nodiscard]] std::optional<core::Error> validatePointForMove(std::size_t index, CurvePoint point) const;
    void sortPoints();

    std::vector<CurvePoint> points_;
};

struct ColorCurves final {
    Curve master;
    Curve red;
    Curve green;
    Curve blue;

    [[nodiscard]] bool isIdentity(float tolerance = 0.00001F) const noexcept;
    void reset();
};

[[nodiscard]] Rgb applyColorCurves(Rgb color, const ColorCurves& curves);

} // namespace colorcore::processing
