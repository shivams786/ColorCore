#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/scopes/ScopeTypes.hpp"
#include "colorcore/threading/ThreadPool.hpp"

#include <stop_token>

namespace colorcore::scopes {

[[nodiscard]] core::Result<Histogram> computeHistogramScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken = {});

[[nodiscard]] core::Result<Histogram> computeHistogramThreaded(
    processing::FrameView frame,
    const ScopeSettings& settings,
    threading::ThreadPool& threadPool,
    std::stop_token stopToken = {});

[[nodiscard]] core::Result<ScopeRaster> computeWaveformScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken = {});

[[nodiscard]] core::Result<ScopeRaster> computeRgbParadeScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken = {});

[[nodiscard]] core::Result<ScopeResult> analyzeScopesScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken = {});

[[nodiscard]] core::Result<ScopeResult> analyzeScopesThreaded(
    processing::FrameView frame,
    const ScopeSettings& settings,
    threading::ThreadPool& threadPool,
    std::stop_token stopToken = {});

} // namespace colorcore::scopes
