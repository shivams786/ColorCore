#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ImageOperation.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/ProcessingWorkspace.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace colorcore::processing {

class ProcessingGraph final {
public:
    ProcessingGraph();
    explicit ProcessingGraph(std::vector<std::unique_ptr<ImageOperation>> operations);

    [[nodiscard]] core::Result<Frame> process(FrameView input, const ProcessingParameters& parameters) const;
    [[nodiscard]] core::Result<FrameView> process(
        FrameView input,
        const ProcessingParameters& parameters,
        ProcessingWorkspace& workspace) const;
    [[nodiscard]] std::size_t operationCount() const noexcept;

private:
    std::vector<std::unique_ptr<ImageOperation>> operations_;
};

} // namespace colorcore::processing
