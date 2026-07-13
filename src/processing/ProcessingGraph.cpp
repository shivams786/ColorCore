#include "colorcore/processing/ProcessingGraph.hpp"

#include "colorcore/processing/ScalarOperations.hpp"

#include <utility>

namespace colorcore::processing {

ProcessingGraph::ProcessingGraph()
    : operations_(createDefaultScalarOperations())
{
}

ProcessingGraph::ProcessingGraph(std::vector<std::unique_ptr<ImageOperation>> operations)
    : operations_(std::move(operations))
{
}

core::Result<Frame> ProcessingGraph::process(FrameView input, const ProcessingParameters& parameters) const
{
    ProcessingWorkspace workspace;
    const auto viewResult = process(input, parameters, workspace);
    if (!viewResult) {
        return core::Result<Frame>::failure(viewResult.error());
    }

    Frame output(viewResult.value().dimensions);
    copyFrame(viewResult.value(), output.mutableView());
    return core::Result<Frame>::success(std::move(output));
}

core::Result<FrameView> ProcessingGraph::process(
    FrameView input,
    const ProcessingParameters& parameters,
    ProcessingWorkspace& workspace) const
{
    const FrameDimensions dimensions = input.dimensions;
    if (dimensions.width == 0U || dimensions.height == 0U || input.pixels == nullptr) {
        return core::Result<FrameView>::failure(core::Error(
            core::ErrorCode::InvalidImageError,
            "Cannot process an empty frame.",
            {}));
    }

    if (const auto error = validateProcessingParameters(parameters)) {
        return core::Result<FrameView>::failure(*error);
    }

    Frame& firstBuffer = workspace.firstBuffer(dimensions);

    if (parameters.isIdentity()) {
        copyFrame(input, firstBuffer.mutableView());
        return core::Result<FrameView>::success(firstBuffer.view());
    }

    Frame& secondBuffer = workspace.secondBuffer(dimensions);
    FrameView current = input;
    Frame* lastWritten = nullptr;
    bool writeFirst = true;
    bool processedAnyOperation = false;

    for (const auto& operation : operations_) {
        if (!operation->enabled(parameters)) {
            continue;
        }

        MutableFrameView destination = writeFirst ? firstBuffer.mutableView() : secondBuffer.mutableView();
        operation->process(current, destination, parameters);
        lastWritten = writeFirst ? &firstBuffer : &secondBuffer;
        current = lastWritten->view();
        writeFirst = !writeFirst;
        processedAnyOperation = true;
    }

    if (!processedAnyOperation) {
        copyFrame(input, firstBuffer.mutableView());
        return core::Result<FrameView>::success(firstBuffer.view());
    }

    if (lastWritten == &firstBuffer) {
        return core::Result<FrameView>::success(firstBuffer.view());
    }

    return core::Result<FrameView>::success(secondBuffer.view());
}

std::size_t ProcessingGraph::operationCount() const noexcept
{
    return operations_.size();
}

} // namespace colorcore::processing
