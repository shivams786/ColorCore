#pragma once

#include "colorcore/processing/Curve.hpp"

#include <cstddef>
#include <vector>

namespace colorcore::processing {

class CurveHistory final {
public:
    explicit CurveHistory(ColorCurves initial = {});

    void commit(ColorCurves curves);
    [[nodiscard]] bool canUndo() const noexcept;
    [[nodiscard]] bool canRedo() const noexcept;
    [[nodiscard]] const ColorCurves& current() const noexcept;
    [[nodiscard]] const ColorCurves& undo();
    [[nodiscard]] const ColorCurves& redo();

private:
    std::vector<ColorCurves> states_;
    std::size_t currentIndex_ = 0;
};

} // namespace colorcore::processing
