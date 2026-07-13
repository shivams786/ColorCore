#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/processing/Rgb.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace colorcore::processing {

enum class LutKind {
    Lut1D,
    Lut3D
};

class CubeLut final {
public:
    CubeLut(
        LutKind kind,
        std::size_t size,
        std::string title,
        Rgb domainMin,
        Rgb domainMax,
        std::vector<Rgb> values);

    [[nodiscard]] LutKind kind() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] const std::string& title() const noexcept;
    [[nodiscard]] Rgb apply(Rgb input, float strength) const;
    [[nodiscard]] std::size_t valueCount() const noexcept;

private:
    [[nodiscard]] Rgb normalize(Rgb input) const noexcept;
    [[nodiscard]] Rgb apply1D(Rgb input) const;
    [[nodiscard]] Rgb apply3D(Rgb input) const;
    [[nodiscard]] const Rgb& value3D(std::size_t r, std::size_t g, std::size_t b) const noexcept;

    LutKind kind_;
    std::size_t size_;
    std::string title_;
    Rgb domainMin_;
    Rgb domainMax_;
    std::vector<Rgb> values_;
};

[[nodiscard]] core::Result<CubeLut> parseCubeLut(std::string_view text);
[[nodiscard]] core::Result<CubeLut> parseCubeLutFile(const std::filesystem::path& path);

} // namespace colorcore::processing
