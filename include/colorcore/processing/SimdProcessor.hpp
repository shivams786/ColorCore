#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/diagnostics/CpuFeatures.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ProcessingBackend.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"

namespace colorcore::processing {

[[nodiscard]] ProcessingBackend selectBackend(ProcessingBackend requested, diagnostics::CpuFeatures features) noexcept;

[[nodiscard]] core::Result<Frame> processFrameWithBackend(
    FrameView input,
    const ProcessingParameters& parameters,
    ProcessingBackend requestedBackend,
    diagnostics::CpuFeatures features);

} // namespace colorcore::processing
