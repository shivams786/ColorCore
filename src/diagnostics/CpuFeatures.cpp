#include "colorcore/diagnostics/CpuFeatures.hpp"

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__GNUC__) || defined(__clang__)
#include <cpuid.h>
#endif

#include <array>
#include <cstdint>

namespace colorcore::diagnostics {
namespace {

struct CpuidResult final {
    std::uint32_t eax = 0;
    std::uint32_t ebx = 0;
    std::uint32_t ecx = 0;
    std::uint32_t edx = 0;
};

[[nodiscard]] CpuidResult cpuid(std::uint32_t leaf, std::uint32_t subleaf = 0U) noexcept
{
    CpuidResult result {};
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    std::array<int, 4> values {};
    __cpuidex(values.data(), static_cast<int>(leaf), static_cast<int>(subleaf));
    result.eax = static_cast<std::uint32_t>(values[0]);
    result.ebx = static_cast<std::uint32_t>(values[1]);
    result.ecx = static_cast<std::uint32_t>(values[2]);
    result.edx = static_cast<std::uint32_t>(values[3]);
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    __cpuid_count(leaf, subleaf, result.eax, result.ebx, result.ecx, result.edx);
#else
    (void)leaf;
    (void)subleaf;
#endif
    return result;
}

[[nodiscard]] std::uint64_t xgetbv0() noexcept
{
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    return _xgetbv(0);
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    std::uint32_t eax = 0;
    std::uint32_t edx = 0;
    __asm__ volatile("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
    return (static_cast<std::uint64_t>(edx) << 32U) | eax;
#else
    return 0U;
#endif
}

[[nodiscard]] bool bitSet(std::uint32_t value, std::uint32_t bit) noexcept
{
    return (value & (1U << bit)) != 0U;
}

} // namespace

CpuFeatures detectCpuFeatures() noexcept
{
    const CpuidResult leaf0 = cpuid(0U);
    if (leaf0.eax < 1U) {
        return CpuFeatures(false, false);
    }

    const CpuidResult leaf1 = cpuid(1U);
    const bool sse41 = bitSet(leaf1.ecx, 19U);
    const bool avx = bitSet(leaf1.ecx, 28U);
    const bool osxsave = bitSet(leaf1.ecx, 27U);
    const bool osSupportsYmm = osxsave && ((xgetbv0() & 0x6U) == 0x6U);

    bool avx2 = false;
    if (leaf0.eax >= 7U && avx && osSupportsYmm) {
        const CpuidResult leaf7 = cpuid(7U, 0U);
        avx2 = bitSet(leaf7.ebx, 5U);
    }

    return CpuFeatures(sse41, avx2);
}

} // namespace colorcore::diagnostics
