#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/threading/ThreadPool.hpp"
#include "colorcore/threading/Tile.hpp"

#include <stop_token>

namespace colorcore::processing {

[[nodiscard]] core::Result<Frame> processFrameMultithreaded(
    FrameView input,
    const ProcessingParameters& parameters,
    threading::ThreadPool& threadPool,
    threading::TileSize tileSize,
    std::stop_token stopToken = {});

} // namespace colorcore::processing
