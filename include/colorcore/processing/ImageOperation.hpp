#pragma once

#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"

#include <string_view>

namespace colorcore::processing {

class ImageOperation {
public:
    virtual ~ImageOperation() = default;

    virtual void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const = 0;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual bool enabled(const ProcessingParameters& parameters) const noexcept = 0;
};

} // namespace colorcore::processing
