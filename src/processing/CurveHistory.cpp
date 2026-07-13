#include "colorcore/processing/CurveHistory.hpp"

#include <cstddef>
#include <utility>

namespace colorcore::processing {

CurveHistory::CurveHistory(ColorCurves initial)
    : states_ { std::move(initial) }
{
}

void CurveHistory::commit(ColorCurves curves)
{
    if (currentIndex_ + 1U < states_.size()) {
        states_.erase(states_.begin() + static_cast<std::ptrdiff_t>(currentIndex_ + 1U), states_.end());
    }

    states_.push_back(std::move(curves));
    currentIndex_ = states_.size() - 1U;
}

bool CurveHistory::canUndo() const noexcept
{
    return currentIndex_ > 0U;
}

bool CurveHistory::canRedo() const noexcept
{
    return currentIndex_ + 1U < states_.size();
}

const ColorCurves& CurveHistory::current() const noexcept
{
    return states_[currentIndex_];
}

const ColorCurves& CurveHistory::undo()
{
    if (canUndo()) {
        --currentIndex_;
    }
    return current();
}

const ColorCurves& CurveHistory::redo()
{
    if (canRedo()) {
        ++currentIndex_;
    }
    return current();
}

} // namespace colorcore::processing
