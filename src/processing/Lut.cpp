#include "colorcore/processing/Lut.hpp"

#include "colorcore/core/Error.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace colorcore::processing {
namespace {

[[nodiscard]] float clamp01(float value) noexcept
{
    return std::clamp(value, 0.0F, 1.0F);
}

[[nodiscard]] float lerp(float a, float b, float t) noexcept
{
    return a + ((b - a) * t);
}

[[nodiscard]] Rgb lerp(Rgb a, Rgb b, float t) noexcept
{
    return Rgb {
        lerp(a.r, b.r, t),
        lerp(a.g, b.g, t),
        lerp(a.b, b.b, t)
    };
}

[[nodiscard]] std::string trim(std::string value)
{
    const auto first = std::ranges::find_if_not(value, [](unsigned char character) {
        return std::isspace(character) != 0;
    });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char character) {
        return std::isspace(character) != 0;
    }).base();

    if (first >= last) {
        return {};
    }

    return std::string(first, last);
}

[[nodiscard]] std::string stripInlineComment(std::string line)
{
    const auto position = line.find('#');
    if (position != std::string::npos) {
        line.erase(position);
    }
    return trim(std::move(line));
}

[[nodiscard]] core::Result<CubeLut> lutError(std::string message, std::string detail = {})
{
    return core::Result<CubeLut>::failure(
        core::Error(core::ErrorCode::LutParseError, std::move(message), std::move(detail)));
}

[[nodiscard]] bool parseRgb(std::istringstream& stream, Rgb& rgb)
{
    return static_cast<bool>(stream >> rgb.r >> rgb.g >> rgb.b);
}

[[nodiscard]] std::string unquoteTitle(std::string title)
{
    title = trim(std::move(title));
    if (title.size() >= 2U && title.front() == '"' && title.back() == '"') {
        return title.substr(1U, title.size() - 2U);
    }
    return title;
}

} // namespace

CubeLut::CubeLut(
    LutKind kind,
    std::size_t size,
    std::string title,
    Rgb domainMin,
    Rgb domainMax,
    std::vector<Rgb> values)
    : kind_(kind)
    , size_(size)
    , title_(std::move(title))
    , domainMin_(domainMin)
    , domainMax_(domainMax)
    , values_(std::move(values))
{
}

LutKind CubeLut::kind() const noexcept
{
    return kind_;
}

std::size_t CubeLut::size() const noexcept
{
    return size_;
}

const std::string& CubeLut::title() const noexcept
{
    return title_;
}

Rgb CubeLut::apply(Rgb input, float strength) const
{
    const float amount = clamp01(strength);
    const Rgb mapped = kind_ == LutKind::Lut1D ? apply1D(input) : apply3D(input);
    return lerp(input, mapped, amount);
}

std::size_t CubeLut::valueCount() const noexcept
{
    return values_.size();
}

Rgb CubeLut::normalize(Rgb input) const noexcept
{
    const auto normalizeChannel = [](float value, float minimum, float maximum) {
        const float range = maximum - minimum;
        if (range == 0.0F) {
            return 0.0F;
        }
        return clamp01((value - minimum) / range);
    };

    return Rgb {
        normalizeChannel(input.r, domainMin_.r, domainMax_.r),
        normalizeChannel(input.g, domainMin_.g, domainMax_.g),
        normalizeChannel(input.b, domainMin_.b, domainMax_.b)
    };
}

Rgb CubeLut::apply1D(Rgb input) const
{
    const Rgb normalized = normalize(input);
    const auto sample = [this](float value, std::size_t channel) {
        const float scaled = value * static_cast<float>(size_ - 1U);
        const auto lower = static_cast<std::size_t>(std::floor(scaled));
        const std::size_t upper = std::min(lower + 1U, size_ - 1U);
        const float t = scaled - static_cast<float>(lower);
        const float a = channel == 0U ? values_[lower].r : (channel == 1U ? values_[lower].g : values_[lower].b);
        const float b = channel == 0U ? values_[upper].r : (channel == 1U ? values_[upper].g : values_[upper].b);
        return lerp(a, b, t);
    };

    return Rgb {
        sample(normalized.r, 0U),
        sample(normalized.g, 1U),
        sample(normalized.b, 2U)
    };
}

Rgb CubeLut::apply3D(Rgb input) const
{
    const Rgb normalized = normalize(input);
    const auto scaledIndex = [this](float value) {
        return value * static_cast<float>(size_ - 1U);
    };

    const float rScaled = scaledIndex(normalized.r);
    const float gScaled = scaledIndex(normalized.g);
    const float bScaled = scaledIndex(normalized.b);
    const auto r0 = static_cast<std::size_t>(std::floor(rScaled));
    const auto g0 = static_cast<std::size_t>(std::floor(gScaled));
    const auto b0 = static_cast<std::size_t>(std::floor(bScaled));
    const std::size_t r1 = std::min(r0 + 1U, size_ - 1U);
    const std::size_t g1 = std::min(g0 + 1U, size_ - 1U);
    const std::size_t b1 = std::min(b0 + 1U, size_ - 1U);
    const float rt = rScaled - static_cast<float>(r0);
    const float gt = gScaled - static_cast<float>(g0);
    const float bt = bScaled - static_cast<float>(b0);

    const Rgb c00 = lerp(value3D(r0, g0, b0), value3D(r1, g0, b0), rt);
    const Rgb c10 = lerp(value3D(r0, g1, b0), value3D(r1, g1, b0), rt);
    const Rgb c01 = lerp(value3D(r0, g0, b1), value3D(r1, g0, b1), rt);
    const Rgb c11 = lerp(value3D(r0, g1, b1), value3D(r1, g1, b1), rt);
    const Rgb c0 = lerp(c00, c10, gt);
    const Rgb c1 = lerp(c01, c11, gt);
    return lerp(c0, c1, bt);
}

const Rgb& CubeLut::value3D(std::size_t r, std::size_t g, std::size_t b) const noexcept
{
    return values_[(r * size_ * size_) + (g * size_) + b];
}

core::Result<CubeLut> parseCubeLut(std::string_view text)
{
    std::istringstream input { std::string(text) };
    std::string line;
    std::string title;
    Rgb domainMin { 0.0F, 0.0F, 0.0F };
    Rgb domainMax { 1.0F, 1.0F, 1.0F };
    std::size_t size = 0U;
    std::optional<LutKind> kind;
    std::vector<Rgb> values;
    std::size_t lineNumber = 0U;

    while (std::getline(input, line)) {
        ++lineNumber;
        line = stripInlineComment(std::move(line));
        if (line.empty()) {
            continue;
        }

        std::istringstream stream(line);
        std::string token;
        stream >> token;

        if (token == "TITLE") {
            std::string rest;
            std::getline(stream, rest);
            title = unquoteTitle(std::move(rest));
        } else if (token == "DOMAIN_MIN") {
            if (!parseRgb(stream, domainMin)) {
                return lutError("Malformed DOMAIN_MIN directive.", std::to_string(lineNumber));
            }
        } else if (token == "DOMAIN_MAX") {
            if (!parseRgb(stream, domainMax)) {
                return lutError("Malformed DOMAIN_MAX directive.", std::to_string(lineNumber));
            }
        } else if (token == "LUT_1D_SIZE" || token == "LUT_3D_SIZE") {
            if (kind) {
                return lutError("Only one LUT size directive is supported.", std::to_string(lineNumber));
            }

            stream >> size;
            if (size < 2U) {
                return lutError("LUT size must be at least 2.", std::to_string(lineNumber));
            }
            kind = token == "LUT_1D_SIZE" ? LutKind::Lut1D : LutKind::Lut3D;
        } else {
            Rgb value {};
            std::istringstream dataStream(line);
            if (!parseRgb(dataStream, value)) {
                return lutError("Unsupported or malformed LUT directive.", token);
            }
            values.push_back(value);
        }
    }

    if (!kind || size == 0U) {
        return lutError("Missing LUT size directive.");
    }

    if (domainMax.r <= domainMin.r || domainMax.g <= domainMin.g || domainMax.b <= domainMin.b) {
        return lutError("DOMAIN_MAX must be greater than DOMAIN_MIN for every channel.");
    }

    const std::size_t expectedValues = *kind == LutKind::Lut1D ? size : size * size * size;
    if (values.size() != expectedValues) {
        return lutError(
            "Incorrect number of LUT entries.",
            "expected " + std::to_string(expectedValues) + ", got " + std::to_string(values.size()));
    }

    return core::Result<CubeLut>::success(CubeLut(*kind, size, std::move(title), domainMin, domainMax, std::move(values)));
}

core::Result<CubeLut> parseCubeLutFile(const std::filesystem::path& path)
{
    std::ifstream stream(path);
    if (!stream) {
        return lutError("Could not open LUT file.", path.string());
    }

    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return parseCubeLut(buffer.str());
}

} // namespace colorcore::processing
