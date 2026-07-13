#include "colorcore/processing/SimdProcessor.hpp"

#include "SimdProcessorInternal.hpp"
#include "colorcore/core/Error.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"

#include <utility>

namespace colorcore::processing {

ProcessingBackend selectBackend(ProcessingBackend requested, diagnostics::CpuFeatures features) noexcept
{
    if (requested == ProcessingBackend::Automatic) {
        if (features.supportsSSE41()) {
            return ProcessingBackend::SSE41;
        }
        if (features.supportsAVX2()) {
            return ProcessingBackend::AVX2;
        }
        return ProcessingBackend::Scalar;
    }

    if (requested == ProcessingBackend::AVX2 && !features.supportsAVX2()) {
        return ProcessingBackend::Scalar;
    }

    if (requested == ProcessingBackend::SSE41 && !features.supportsSSE41()) {
        return ProcessingBackend::Scalar;
    }

    return requested;
}

core::Result<Frame> processFrameWithBackend(
    FrameView input,
    const ProcessingParameters& parameters,
    ProcessingBackend requestedBackend,
    diagnostics::CpuFeatures features)
{
    if (input.dimensions.width == 0U || input.dimensions.height == 0U || input.pixels == nullptr) {
        return core::Result<Frame>::failure(core::Error(
            core::ErrorCode::InvalidImageError,
            "Cannot process an empty frame.",
            {}));
    }

    if (const auto error = validateProcessingParameters(parameters)) {
        return core::Result<Frame>::failure(*error);
    }

    const ProcessingBackend selected = selectBackend(requestedBackend, features);
    if (selected == ProcessingBackend::AVX2) {
        return core::Result<Frame>::success(simd_detail::processFrameAVX2Unchecked(input, parameters));
    }

    if (selected == ProcessingBackend::SSE41) {
        return core::Result<Frame>::success(simd_detail::processFrameSSE41Unchecked(input, parameters));
    }

    ProcessingGraph graph;
    return graph.process(input, parameters);
}

} // namespace colorcore::processing
