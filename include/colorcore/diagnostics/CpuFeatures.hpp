#pragma once

namespace colorcore::diagnostics {

class CpuFeatures final {
public:
    constexpr CpuFeatures(bool sse41, bool avx2) noexcept
        : supportsSSE41_(sse41)
        , supportsAVX2_(avx2)
    {
    }

    [[nodiscard]] constexpr bool supportsSSE41() const noexcept
    {
        return supportsSSE41_;
    }

    [[nodiscard]] constexpr bool supportsAVX2() const noexcept
    {
        return supportsAVX2_;
    }

private:
    bool supportsSSE41_ = false;
    bool supportsAVX2_ = false;
};

[[nodiscard]] CpuFeatures detectCpuFeatures() noexcept;

} // namespace colorcore::diagnostics
