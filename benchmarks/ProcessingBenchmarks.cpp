#include "colorcore/diagnostics/HardwareInfo.hpp"
#include "colorcore/processing/MultithreadedProcessor.hpp"
#include "colorcore/processing/ProcessingBackend.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/SimdProcessor.hpp"
#include "colorcore/scopes/ScopeAnalyzer.hpp"
#include "colorcore/threading/ThreadPool.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

struct BenchmarkInput final {
    std::string name;
    colorcore::processing::FrameDimensions dimensions{};
    std::size_t iterations = 3;
};

struct Measurement final {
    double averageMs = 0.0;
    double minimumMs = 0.0;
    double maximumMs = 0.0;
    double standardDeviationMs = 0.0;
    double percentile95Ms = 0.0;
};

struct BenchmarkResult final {
    std::string inputName;
    std::string operation;
    std::string backend;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::size_t iterations = 0;
    std::size_t workerCount = 0;
    std::uint32_t tileWidth = 0;
    std::uint32_t tileHeight = 0;
    std::size_t inputBytes = 0;
    Measurement measurement{};
    double framesPerSecond = 0.0;
    double speedupVsScalar = 0.0;
};

[[nodiscard]] colorcore::processing::Frame makeFrame(colorcore::processing::FrameDimensions dimensions) {
    colorcore::processing::Frame frame(dimensions);
    auto pixels = frame.mutablePixels();
    for (std::size_t index = 0; index < pixels.size(); index += colorcore::processing::rgbaChannelCount) {
        const float seed = static_cast<float>((index / colorcore::processing::rgbaChannelCount) % 251U) / 251.0F;
        pixels[index] = seed;
        pixels[index + 1U] = 1.0F - seed;
        pixels[index + 2U] = seed * 0.5F;
        pixels[index + 3U] = 1.0F;
    }
    return frame;
}

[[nodiscard]] colorcore::processing::ProcessingParameters benchmarkParameters() {
    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 0.5F;
    parameters.contrast = 1.2F;
    parameters.saturation = 0.8F;
    parameters.gamma = 1.1F;
    parameters.grayscaleEnabled = false;
    return parameters;
}

[[nodiscard]] std::string backendName(colorcore::processing::ProcessingBackend backend) {
    switch (backend) {
    case colorcore::processing::ProcessingBackend::Scalar:
        return "scalar";
    case colorcore::processing::ProcessingBackend::MultithreadedScalar:
        return "multithreaded-scalar";
    case colorcore::processing::ProcessingBackend::SSE41:
        return "sse4.1";
    case colorcore::processing::ProcessingBackend::AVX2:
        return "avx2";
    case colorcore::processing::ProcessingBackend::Automatic:
        return "automatic";
    }
    return "unknown";
}

[[nodiscard]] Measurement summarize(std::vector<double> samples) {
    if (samples.empty()) {
        return {};
    }

    std::sort(samples.begin(), samples.end());
    const double sum = std::accumulate(samples.begin(), samples.end(), 0.0);
    const double average = sum / static_cast<double>(samples.size());

    double variance = 0.0;
    for (const double sample : samples) {
        const double delta = sample - average;
        variance += delta * delta;
    }
    variance /= static_cast<double>(samples.size());

    const std::size_t p95Index = static_cast<std::size_t>(std::ceil(static_cast<double>(samples.size()) * 0.95) - 1.0);
    return Measurement{average, samples.front(), samples.back(), std::sqrt(variance),
                       samples[std::min(p95Index, samples.size() - 1U)]};
}

[[nodiscard]] Measurement measure(std::size_t iterations, const std::function<void()>& function) {
    function();

    std::vector<double> samples;
    samples.reserve(iterations);
    for (std::size_t iteration = 0; iteration < iterations; ++iteration) {
        const auto start = std::chrono::steady_clock::now();
        function();
        const auto end = std::chrono::steady_clock::now();
        const std::chrono::duration<double, std::milli> elapsed = end - start;
        samples.push_back(elapsed.count());
    }

    return summarize(std::move(samples));
}

template <typename T> void requireResult(const colorcore::core::Result<T>& result) {
    if (!result) {
        throw std::runtime_error(result.error().message());
    }
}

[[nodiscard]] std::string jsonEscape(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size() + 2U);
    for (const char character : text) {
        switch (character) {
        case '\\':
            escaped.append("\\\\");
            break;
        case '"':
            escaped.append("\\\"");
            break;
        case '\n':
            escaped.append("\\n");
            break;
        case '\r':
            escaped.append("\\r");
            break;
        case '\t':
            escaped.append("\\t");
            break;
        default:
            escaped.push_back(character);
            break;
        }
    }
    return escaped;
}

[[nodiscard]] std::string buildType() {
#if defined(NDEBUG)
    return "Release";
#else
    return "Debug";
#endif
}

[[nodiscard]] std::string formatDouble(double value) {
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(4) << value;
    return stream.str();
}

[[nodiscard]] double scalarBaselineFor(const std::vector<BenchmarkResult>& results, const std::string& inputName,
                                       const std::string& operation) {
    for (const auto& result : results) {
        if (result.inputName == inputName && result.operation == operation && result.backend == "scalar") {
            return result.measurement.averageMs;
        }
    }
    return 0.0;
}

void addProcessingBenchmarks(std::vector<BenchmarkResult>& results, const BenchmarkInput& inputSpec,
                             const colorcore::processing::Frame& input,
                             const colorcore::processing::ProcessingParameters& parameters,
                             const colorcore::diagnostics::CpuFeatures& features) {
    const colorcore::processing::ProcessingGraph graph;
    auto recordBackend = [&](std::string backend, std::size_t workers, std::uint32_t tileWidth,
                             std::uint32_t tileHeight, const std::function<void()>& function) {
        BenchmarkResult result;
        result.inputName = inputSpec.name;
        result.operation = "full-grading-pipeline";
        result.backend = std::move(backend);
        result.width = inputSpec.dimensions.width;
        result.height = inputSpec.dimensions.height;
        result.iterations = inputSpec.iterations;
        result.workerCount = workers;
        result.tileWidth = tileWidth;
        result.tileHeight = tileHeight;
        result.inputBytes = input.sizeBytes();
        result.measurement = measure(inputSpec.iterations, function);
        result.framesPerSecond = result.measurement.averageMs > 0.0 ? 1000.0 / result.measurement.averageMs : 0.0;
        const double baseline = scalarBaselineFor(results, result.inputName, result.operation);
        result.speedupVsScalar = baseline > 0.0 ? baseline / result.measurement.averageMs : 1.0;
        results.push_back(std::move(result));
    };

    recordBackend("scalar", 1U, 0U, 0U, [&]() {
        const auto result = graph.process(input.view(), parameters);
        requireResult(result);
    });

    recordBackend(backendName(colorcore::processing::ProcessingBackend::Automatic), 1U, 0U, 0U, [&]() {
        const auto result = colorcore::processing::processFrameWithBackend(
            input.view(), parameters, colorcore::processing::ProcessingBackend::Automatic, features);
        requireResult(result);
    });

    if (features.supportsSSE41()) {
        recordBackend(backendName(colorcore::processing::ProcessingBackend::SSE41), 1U, 0U, 0U, [&]() {
            const auto result = colorcore::processing::processFrameWithBackend(
                input.view(), parameters, colorcore::processing::ProcessingBackend::SSE41, features);
            requireResult(result);
        });
    }

    if (features.supportsAVX2()) {
        recordBackend(backendName(colorcore::processing::ProcessingBackend::AVX2), 1U, 0U, 0U, [&]() {
            const auto result = colorcore::processing::processFrameWithBackend(
                input.view(), parameters, colorcore::processing::ProcessingBackend::AVX2, features);
            requireResult(result);
        });
    }

    for (const std::size_t workers : {2U, 4U}) {
        if (std::thread::hardware_concurrency() < workers) {
            continue;
        }
        colorcore::threading::ThreadPool pool(workers, 512U);
        recordBackend("multithreaded-scalar", workers, 128U, 64U, [&]() {
            const auto result = colorcore::processing::processFrameMultithreaded(
                input.view(), parameters, pool, colorcore::threading::TileSize{128U, 64U});
            requireResult(result);
        });
    }
}

void addScopeBenchmarks(std::vector<BenchmarkResult>& results, const BenchmarkInput& inputSpec,
                        const colorcore::processing::Frame& input) {
    colorcore::scopes::ScopeSettings settings;
    settings.histogramBins = 256U;
    settings.maximumAnalysisWidth = 640U;
    settings.maximumAnalysisHeight = 360U;

    auto recordScope = [&](std::string backend, std::size_t workers, const std::function<void()>& function) {
        BenchmarkResult result;
        result.inputName = inputSpec.name;
        result.operation = "histogram";
        result.backend = std::move(backend);
        result.width = inputSpec.dimensions.width;
        result.height = inputSpec.dimensions.height;
        result.iterations = inputSpec.iterations;
        result.workerCount = workers;
        result.inputBytes = input.sizeBytes();
        result.measurement = measure(inputSpec.iterations, function);
        result.framesPerSecond = result.measurement.averageMs > 0.0 ? 1000.0 / result.measurement.averageMs : 0.0;
        const double baseline = scalarBaselineFor(results, result.inputName, result.operation);
        result.speedupVsScalar = baseline > 0.0 ? baseline / result.measurement.averageMs : 1.0;
        results.push_back(std::move(result));
    };

    recordScope("scalar", 1U, [&]() {
        const auto result = colorcore::scopes::computeHistogramScalar(input.view(), settings);
        requireResult(result);
    });

    if (std::thread::hardware_concurrency() >= 2U) {
        colorcore::threading::ThreadPool pool(2U, 64U);
        recordScope("threaded", 2U, [&]() {
            const auto result = colorcore::scopes::computeHistogramThreaded(input.view(), settings, pool);
            requireResult(result);
        });
    }
}

void writeReports(const std::vector<BenchmarkResult>& results, const colorcore::diagnostics::HardwareInfo& hardware,
                  const colorcore::diagnostics::DependencyVersions& dependencies,
                  const std::filesystem::path& outputDirectory) {
    std::filesystem::create_directories(outputDirectory);

    {
        std::ofstream csv(outputDirectory / "processing_benchmarks.csv");
        csv << "input,operation,backend,width,height,iterations,workers,tile_width,tile_height,input_bytes,"
               "average_ms,min_ms,max_ms,stddev_ms,p95_ms,fps,speedup_vs_scalar\n";
        for (const auto& result : results) {
            csv << result.inputName << ',' << result.operation << ',' << result.backend << ',' << result.width << ','
                << result.height << ',' << result.iterations << ',' << result.workerCount << ',' << result.tileWidth
                << ',' << result.tileHeight << ',' << result.inputBytes << ',' << result.measurement.averageMs << ','
                << result.measurement.minimumMs << ',' << result.measurement.maximumMs << ','
                << result.measurement.standardDeviationMs << ',' << result.measurement.percentile95Ms << ','
                << result.framesPerSecond << ',' << result.speedupVsScalar << '\n';
        }
    }

    {
        std::ofstream markdown(outputDirectory / "processing_benchmarks.md");
        markdown << "# Processing Benchmarks\n\n";
        markdown << "Build type: " << buildType() << "\n\n";
        markdown << "CPU: " << hardware.cpuBrand << "\n\n";
        markdown << "Compiler: " << hardware.compiler << "\n\n";
        markdown << "Logical cores: " << hardware.logicalCoreCount << "\n\n";
        markdown << "OpenCV: " << dependencies.opencv << "\n\n";
        markdown << "FFmpeg libavutil: " << dependencies.ffmpeg << "\n\n";
        markdown << "| Input | Operation | Backend | Workers | Avg ms | Min ms | Max ms | Stddev ms | P95 ms | FPS | "
                    "Speedup |\n";
        markdown << "| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n";
        for (const auto& result : results) {
            markdown << "| " << result.inputName << " | " << result.operation << " | " << result.backend << " | "
                     << result.workerCount << " | " << formatDouble(result.measurement.averageMs) << " | "
                     << formatDouble(result.measurement.minimumMs) << " | "
                     << formatDouble(result.measurement.maximumMs) << " | "
                     << formatDouble(result.measurement.standardDeviationMs) << " | "
                     << formatDouble(result.measurement.percentile95Ms) << " | " << formatDouble(result.framesPerSecond)
                     << " | " << formatDouble(result.speedupVsScalar) << " |\n";
        }
    }

    {
        std::ofstream json(outputDirectory / "processing_benchmarks.json");
        json << "{\n";
        json << "  \"build_type\": \"" << buildType() << "\",\n";
        json << "  \"hardware\": {\n";
        json << "    \"operating_system\": \"" << jsonEscape(hardware.operatingSystem) << "\",\n";
        json << "    \"compiler\": \"" << jsonEscape(hardware.compiler) << "\",\n";
        json << "    \"cpu\": \"" << jsonEscape(hardware.cpuBrand) << "\",\n";
        json << "    \"logical_cores\": " << hardware.logicalCoreCount << ",\n";
        json << "    \"sse41\": " << (hardware.cpuFeatures.supportsSSE41() ? "true" : "false") << ",\n";
        json << "    \"avx2\": " << (hardware.cpuFeatures.supportsAVX2() ? "true" : "false") << "\n";
        json << "  },\n";
        json << "  \"dependencies\": {\n";
        json << "    \"opencv\": \"" << jsonEscape(dependencies.opencv) << "\",\n";
        json << "    \"ffmpeg_libavutil\": \"" << jsonEscape(dependencies.ffmpeg) << "\"\n";
        json << "  },\n";
        json << "  \"results\": [\n";
        for (std::size_t index = 0; index < results.size(); ++index) {
            const auto& result = results[index];
            json << "    {"
                 << " \"input\": \"" << jsonEscape(result.inputName) << "\","
                 << " \"operation\": \"" << jsonEscape(result.operation) << "\","
                 << " \"backend\": \"" << jsonEscape(result.backend) << "\","
                 << " \"width\": " << result.width << ',' << " \"height\": " << result.height << ','
                 << " \"iterations\": " << result.iterations << ',' << " \"workers\": " << result.workerCount << ','
                 << " \"tile_width\": " << result.tileWidth << ',' << " \"tile_height\": " << result.tileHeight << ','
                 << " \"input_bytes\": " << result.inputBytes << ','
                 << " \"average_ms\": " << result.measurement.averageMs << ','
                 << " \"minimum_ms\": " << result.measurement.minimumMs << ','
                 << " \"maximum_ms\": " << result.measurement.maximumMs << ','
                 << " \"stddev_ms\": " << result.measurement.standardDeviationMs << ','
                 << " \"p95_ms\": " << result.measurement.percentile95Ms << ','
                 << " \"fps\": " << result.framesPerSecond << ','
                 << " \"speedup_vs_scalar\": " << result.speedupVsScalar << " }";
            if (index + 1U < results.size()) {
                json << ',';
            }
            json << '\n';
        }
        json << "  ]\n";
        json << "}\n";
    }
}

} // namespace

int main() {
    try {
        const auto hardware = colorcore::diagnostics::collectHardwareInfo();
        const auto dependencies = colorcore::diagnostics::collectDependencyVersions();
        const auto parameters = benchmarkParameters();
        const std::vector<BenchmarkInput> inputs{
            {"1280x720", {1280U, 720U}, 5U}, {"1920x1080", {1920U, 1080U}, 3U}, {"3840x2160", {3840U, 2160U}, 2U}};

        std::vector<BenchmarkResult> results;
        for (const auto& inputSpec : inputs) {
            std::cout << "Benchmarking " << inputSpec.name << "...\n";
            const auto input = makeFrame(inputSpec.dimensions);
            addProcessingBenchmarks(results, inputSpec, input, parameters, hardware.cpuFeatures);
            addScopeBenchmarks(results, inputSpec, input);
        }

        writeReports(results, hardware, dependencies, std::filesystem::path("benchmark-results"));
        std::cout << "Wrote benchmark-results/processing_benchmarks.{csv,json,md}\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Benchmark failed: " << exception.what() << '\n';
        return 1;
    }
}
