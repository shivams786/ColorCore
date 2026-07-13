# Project Specification: ColorCore

## CPU-Optimized Image and Video Color-Grading Engine

Build a professional desktop application named **ColorCore**, a CPU-first image and video color-grading engine designed to run efficiently on ordinary consumer laptops.

The application must demonstrate strong practical knowledge of:

* modern C++,
* C++ memory management,
* STL containers and algorithms,
* multithreading,
* synchronization,
* thread pools,
* SIMD optimization,
* image processing,
* video processing,
* color algorithms,
* FFmpeg,
* OpenCV,
* desktop application development,
* profiling,
* debugging,
* testing,
* software architecture,
* performance optimization.

The project must not require expensive or high-end hardware.

The target system should be:

* 4-core laptop CPU,
* 8 GB RAM,
* integrated graphics,
* Windows or Linux,
* no CUDA-capable GPU,
* no dedicated graphics card,
* no cloud services,
* no paid APIs,
* no machine-learning inference requirement.

The application should remain usable on entry-level and mid-range laptops by using proxy media, reduced-resolution previews, bounded queues, reusable buffers, multithreading, adaptive quality, and SIMD acceleration.

---

# 1. Project Objective

ColorCore should allow users to:

1. Open PNG, JPEG, BMP, TIFF, and supported video files.
2. Display images and video frames in a desktop interface.
3. Apply color adjustments in real time.
4. Compare the original and processed result.
5. Apply RGB curves.
6. Load and apply `.cube` LUT files.
7. View image-analysis scopes.
8. Play processed video using CPU-optimized preview modes.
9. Generate lower-resolution proxy files for demanding videos.
10. Export processed images.
11. Export graded videos using FFmpeg.
12. Compare scalar, multithreaded, and SIMD performance.
13. View live processing and memory statistics.
14. Run safely on a normal laptop without dedicated graphics hardware.

The project must prioritize correct architecture, measurable performance, stability, and documentation over excessive UI decoration.

---

# 2. Required Technology Stack

Use the following technologies:

* **Programming language:** C++20
* **Desktop UI:** Qt 6 Widgets
* **Image processing:** OpenCV
* **Video decoding and encoding:** FFmpeg libraries
* **Build system:** CMake
* **Testing:** GoogleTest
* **Benchmarking:** Google Benchmark or a custom benchmark framework
* **Logging:** spdlog or a lightweight custom logger
* **Configuration files:** JSON using nlohmann/json
* **Static analysis:** clang-tidy
* **Formatting:** clang-format
* **Memory debugging:** AddressSanitizer
* **Undefined behavior detection:** UndefinedBehaviorSanitizer
* **Concurrency debugging:** ThreadSanitizer where supported
* **SIMD:** SSE4.1 and AVX2 where available
* **Fallback:** portable scalar C++ implementation

Do not require:

* CUDA,
* OpenCL,
* Vulkan,
* a dedicated NVIDIA or AMD GPU,
* neural-network models,
* cloud storage,
* user authentication,
* REST APIs,
* web frontend frameworks.

Qt or basic OpenGL may be used only to display the processed frame. The main color-processing pipeline must work entirely on the CPU.

---

# 3. Hardware and Performance Goals

Design the application for this minimum target:

```text
CPU: 4 physical or logical cores
RAM: 8 GB
GPU: Integrated graphics
Storage: 3 GB free
Display: 1366 × 768 or higher
```

Target preview behavior:

* 1080p images should update interactively.
* 1080p video should play using draft or balanced preview mode.
* 4K media may use 540p or 720p proxies.
* Scope processing should use reduced-resolution analysis frames.
* RAM usage should remain bounded.
* The UI thread must never perform expensive decoding or image processing.
* Thread creation must not occur for every frame.
* Large frame buffers must be reused whenever possible.

Do not promise a fixed frame rate before measuring it.

---

# 4. Core Features

## 4.1 Image loading

Support:

* PNG,
* JPEG,
* BMP,
* TIFF,
* optionally EXR.

Display:

* file name,
* image width,
* image height,
* bit depth,
* channel count,
* approximate memory usage.

Provide clear errors for:

* unsupported files,
* corrupted files,
* inaccessible files,
* empty images,
* unsupported channel formats.

---

## 4.2 Video loading

Use FFmpeg libraries directly.

Do not execute FFmpeg through shell commands for decoding or playback.

Use:

* `libavformat`,
* `libavcodec`,
* `libswscale`,
* optionally `libswresample`.

Extract and display:

* duration,
* resolution,
* frame rate,
* codec,
* pixel format,
* video bitrate,
* audio codec,
* audio sample rate,
* estimated frame count.

Support at minimum:

* MP4,
* MOV where supported,
* MKV where supported,
* AVI where supported.

---

# 5. Desktop User Interface

Create a professional Qt 6 interface.

## Main window layout

The main window should contain:

* menu bar,
* toolbar,
* media information panel,
* central preview viewport,
* grading controls panel,
* scopes panel,
* performance panel,
* status bar.

## Menu bar

Include:

### File

* Open Image
* Open Video
* Save Processed Image
* Export Video
* Recent Files
* Exit

### Edit

* Undo
* Redo
* Reset Current Adjustment
* Reset All Adjustments

### View

* Show Histogram
* Show Waveform
* Show RGB Parade
* Show Performance Panel
* Fullscreen Preview

### Processing

* Scalar Backend
* Multithreaded Backend
* SIMD Backend
* Automatic Backend
* Draft Preview
* Balanced Preview
* Full Preview

### Help

* About
* Hardware Information
* Diagnostics
* Open Logs Folder

---

## Preview viewport

The viewport must support:

* fit to window,
* 25%, 50%, 100%, and 200% zoom,
* mouse-wheel zoom,
* click-and-drag panning,
* fullscreen preview,
* black or checkerboard background,
* pixel coordinate display,
* RGB value under cursor,
* before-and-after comparison,
* side-by-side comparison,
* vertical split view,
* horizontal split view.

The image must preserve aspect ratio.

Do not stretch the image to fill the viewport.

---

# 6. Color Processing Controls

Implement all processing initially using a correct scalar CPU reference path.

Later, add multithreaded and SIMD implementations.

## 6.1 Exposure

Range:

```text
-5.0 to +5.0 stops
```

Use a multiplicative exposure transformation:

```text
output = input × 2^exposure
```

Use floating-point intermediate values.

Do not immediately clamp intermediate results after each operation.

---

## 6.2 Contrast

Provide:

* contrast amount,
* configurable contrast pivot.

Use pivot-based contrast:

```text
output = (input - pivot) × contrast + pivot
```

Document the exact mapping from UI values to processing values.

---

## 6.3 Saturation

Compute luminance and interpolate between grayscale and the original color.

Use documented luminance coefficients.

Example:

```text
luminance = R × 0.2126 + G × 0.7152 + B × 0.0722
output = luminance + saturation × (input - luminance)
```

---

## 6.4 Vibrance

Implement vibrance separately from saturation.

Vibrance should:

* affect low-saturation colors more strongly,
* affect already saturated colors less,
* optionally protect skin-tone-like hue ranges.

Document the formula and limitations.

---

## 6.5 Temperature and tint

Implement:

* temperature control,
* tint control.

A basic version may use channel scaling.

A stronger version should use:

1. RGB-to-XYZ conversion,
2. XYZ-to-LMS conversion,
3. chromatic adaptation,
4. LMS-to-XYZ conversion,
5. XYZ-to-RGB conversion.

Document the reference white and assumptions.

---

## 6.6 Highlights and shadows

Implement separate tonal controls.

Highlights should primarily affect bright pixels.

Shadows should primarily affect dark pixels.

Use smooth masks instead of hard thresholds.

---

## 6.7 Whites and blacks

Implement white-point and black-point controls.

Avoid introducing discontinuities or excessive clipping.

---

## 6.8 Gamma

Implement gamma correction with safe handling of:

* zero values,
* negative intermediate values,
* invalid parameters,
* floating-point overflow.

---

## 6.9 Lift, gamma, gain, and offset

Provide professional grading controls:

* lift,
* gamma,
* gain,
* offset.

Support independent red, green, and blue values where practical.

---

## 6.10 Grayscale

Implement a luminance-based grayscale operation.

Do not use a simple arithmetic mean unless it is an explicitly selectable mode.

---

## 6.11 Sharpen

Implement an unsharp-mask or convolution-based sharpen operation.

Controls:

* strength,
* radius,
* threshold.

Handle image edges correctly.

---

## 6.12 Blur

Implement Gaussian blur.

Controls:

* radius,
* sigma.

For multithreaded tiled processing, correctly handle neighboring pixels at tile boundaries.

---

# 7. Processing Pipeline

Create a configurable processing graph.

Recommended order:

```text
Input Frame
    ↓
Pixel Format Conversion
    ↓
Linearization
    ↓
Exposure
    ↓
Temperature and Tint
    ↓
Lift / Gamma / Gain / Offset
    ↓
Contrast
    ↓
Highlights and Shadows
    ↓
Curves
    ↓
Saturation and Vibrance
    ↓
LUT
    ↓
Sharpen
    ↓
Output Transform
    ↓
Preview or Export
```

The processing graph should allow operations to be:

* enabled,
* disabled,
* reordered later,
* reset independently.

Do not hard-code all operations inside one giant function.

Suggested interface:

```cpp
class ImageOperation {
public:
    virtual ~ImageOperation() = default;

    virtual void process(
        const FrameView& input,
        MutableFrameView output,
        const ProcessingContext& context
    ) const = 0;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual bool enabled() const noexcept = 0;
};
```

---

# 8. Image and Frame Representation

Create explicit frame types.

Example:

```cpp
enum class PixelFormat {
    Gray8,
    RGB8,
    BGR8,
    RGBA8,
    BGRA8,
    RGB16,
    RGB32F
};

struct FrameDimensions {
    std::uint32_t width;
    std::uint32_t height;
};

struct VideoTimestamp {
    std::int64_t value;
    std::int32_t timeBaseNumerator;
    std::int32_t timeBaseDenominator;
};

class Frame {
public:
    Frame(
        FrameDimensions dimensions,
        PixelFormat format,
        std::size_t strideBytes
    );

    [[nodiscard]] std::span<const std::byte> data() const noexcept;
    [[nodiscard]] std::span<std::byte> mutableData() noexcept;
    [[nodiscard]] FrameDimensions dimensions() const noexcept;
    [[nodiscard]] PixelFormat format() const noexcept;
    [[nodiscard]] std::size_t strideBytes() const noexcept;
    [[nodiscard]] std::size_t sizeBytes() const noexcept;

private:
    FrameDimensions dimensions_;
    PixelFormat format_;
    std::size_t strideBytes_;
    std::vector<std::byte> storage_;
};
```

Avoid owning raw pointers.

Use views for non-owning frame access.

---

# 9. Memory Management

Demonstrate deliberate memory ownership.

Requirements:

* use RAII,
* avoid manual `new` and `delete`,
* use `std::unique_ptr` for exclusive ownership,
* use `std::shared_ptr` only when ownership is truly shared,
* use references or views for non-owning access,
* reuse large buffers,
* avoid per-frame heap allocation,
* bound frame queue capacity,
* release unused caches,
* report approximate allocated memory.

Implement a reusable frame pool.

Example:

```cpp
class FramePool {
public:
    explicit FramePool(std::size_t maximumBytes);

    std::shared_ptr<Frame> acquire(
        FrameDimensions dimensions,
        PixelFormat format
    );

    void trim();

    [[nodiscard]] std::size_t allocatedBytes() const noexcept;
    [[nodiscard]] std::size_t availableFrameCount() const noexcept;

private:
    // Thread-safe storage of reusable frames.
};
```

The pool must have a configurable memory limit.

Frames should return safely to the pool when no longer used.

---

# 10. Preview Quality Modes

Implement three processing modes.

## Draft mode

* process at one-quarter resolution,
* reduce scope resolution,
* prioritize responsiveness.

## Balanced mode

* process at one-half resolution,
* use medium scope resolution,
* default mode for ordinary laptops.

## Full mode

* process at original resolution,
* use for still-image inspection and export verification.

During slider movement:

1. temporarily use draft or balanced resolution,
2. process the full-resolution frame after the user stops moving the control.

Use a debounce timer for the full-resolution refresh.

---

# 11. Multithreading

Implement a persistent thread pool.

Do not create worker threads for every image or video frame.

Use:

* `std::jthread`,
* `std::stop_token`,
* `std::mutex`,
* `std::condition_variable_any`,
* `std::atomic`,
* `std::future`,
* `std::packaged_task` where appropriate.

Suggested API:

```cpp
class ThreadPool {
public:
    explicit ThreadPool(std::size_t workerCount);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    template <typename Function>
    auto submit(Function&& function)
        -> std::future<std::invoke_result_t<Function>>;

    void waitUntilIdle();
    void requestStop();

    [[nodiscard]] std::size_t workerCount() const noexcept;
    [[nodiscard]] std::size_t queuedTaskCount() const noexcept;
    [[nodiscard]] std::size_t activeTaskCount() const noexcept;

private:
    // Persistent workers and synchronized task queue.
};
```

Requirements:

* clean shutdown,
* exception propagation,
* no busy waiting,
* no detached threads,
* bounded task queue where practical,
* metrics for queued and active work,
* support move-only tasks if possible.

---

# 12. Tiled Processing

Split frames into tiles for parallel processing.

Example tile sizes:

* 64 × 64,
* 128 × 64,
* 128 × 128.

Allow tile size to be benchmarked.

Each tile task should contain:

* x coordinate,
* y coordinate,
* width,
* height,
* halo region where required.

For local pixel operations such as exposure and saturation, tiles can be processed independently.

For neighborhood filters such as blur and sharpen, include halo pixels so tile boundaries remain visually correct.

Requirements:

* deterministic output,
* no overlapping writes,
* correct edge handling,
* no false assumptions about contiguous row data,
* support image strides.

---

# 13. Bounded Producer-Consumer Queue

Implement a reusable bounded queue for video packets and frames.

Example:

```cpp
template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity);

    bool push(T item, std::stop_token stopToken);
    std::optional<T> pop(std::stop_token stopToken);

    void clear();
    void close();

    [[nodiscard]] bool isClosed() const;
    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] std::size_t capacity() const noexcept;

private:
    std::deque<T> queue_;
    std::size_t capacity_;

    mutable std::mutex mutex_;
    std::condition_variable_any notEmpty_;
    std::condition_variable_any notFull_;
    bool closed_ = false;
};
```

Requirements:

* blocking push and pop,
* cancellation support,
* close operation,
* safe shutdown,
* move-only type support,
* no busy waiting,
* no lost wakeups.

Recommended capacities:

```text
Compressed packet queue: 24–48 packets
Decoded frame queue: 4–8 frames
Processed preview queue: 2–4 frames
```

Make capacities configurable.

---

# 14. SIMD Backend

Implement separate processing backends:

* scalar,
* SSE4.1,
* AVX2,
* automatic selection.

Start with SIMD implementations for:

* exposure,
* contrast,
* saturation,
* grayscale.

Requirements:

* runtime CPU feature detection,
* scalar fallback,
* unaligned load handling,
* tail-element processing,
* correct stride handling,
* numerical comparison against scalar output,
* no crashes on unsupported CPUs.

Suggested interface:

```cpp
enum class ProcessingBackend {
    Scalar,
    MultithreadedScalar,
    SSE41,
    AVX2,
    Automatic
};

class CpuFeatures {
public:
    [[nodiscard]] bool supportsSSE41() const noexcept;
    [[nodiscard]] bool supportsAVX2() const noexcept;
};
```

Do not claim SIMD improvement without benchmarks.

---

# 15. RGB Curves

Implement:

* master RGB curve,
* red channel curve,
* green channel curve,
* blue channel curve.

UI requirements:

* draggable control points,
* add point,
* remove point,
* reset curve,
* numeric coordinate display,
* undo and redo.

Curve requirements:

* points remain ordered by x coordinate,
* endpoints remain valid,
* output is smooth,
* excessive overshoot is avoided,
* identity curve must leave the input unchanged.

Use one of:

* monotonic cubic interpolation,
* cubic Hermite interpolation,
* Catmull-Rom interpolation with overshoot control.

Precompute the curve into a lookup table.

Suggested LUT sizes:

* 256 entries for 8-bit preview,
* 1024 or 4096 entries for higher precision.

---

# 16. `.cube` LUT Support

Implement a robust `.cube` file parser.

Support:

* comments,
* blank lines,
* `TITLE`,
* `DOMAIN_MIN`,
* `DOMAIN_MAX`,
* `LUT_1D_SIZE`,
* `LUT_3D_SIZE`,
* floating-point entries.

Support:

* 1D LUT,
* 3D LUT,
* LUT enable and disable,
* LUT intensity,
* trilinear interpolation.

Stretch goal:

* tetrahedral interpolation.

Provide clear errors for:

* unsupported directives,
* incomplete data,
* incorrect number of entries,
* invalid values,
* invalid dimensions,
* malformed domain values.

Test using:

* identity LUT,
* grayscale LUT,
* inverted LUT,
* malformed LUT,
* non-default domains.

---

# 17. Histogram

Implement:

* luminance histogram,
* RGB histogram,
* selectable number of bins,
* logarithmic and linear display modes.

Supported bin counts:

* 256,
* 512,
* 1024.

## Scalar implementation

Create a clear reference implementation.

## Multithreaded implementation

Use thread-local histograms.

Each worker should:

1. process a separate region,
2. update its private histogram,
3. participate in a final reduction.

Do not use one shared atomic increment for every pixel.

The histogram should be computed using a reduced-resolution analysis frame during video playback.

---

# 18. Waveform Monitor

Implement a luminance waveform.

For each analyzed pixel:

* map source x-coordinate to scope x-coordinate,
* convert luminance to scope y-coordinate,
* accumulate sample intensity.

Support:

* adjustable scope width and height,
* density scaling,
* linear or logarithmic intensity,
* analysis downsampling,
* configurable refresh rate.

For weak hardware, allow scopes to update at:

* every frame,
* every second frame,
* every fourth frame,
* fixed 10 FPS,
* fixed 5 FPS.

---

# 19. RGB Parade

Implement separate waveform regions for:

* red,
* green,
* blue.

Display the channels side by side.

Use the same reduced-resolution analysis mechanism as the waveform monitor.

---

# 20. Proxy Video Workflow

Implement proxy media for high-resolution or difficult video.

When a user imports a video, estimate whether proxy generation is recommended using:

* resolution,
* frame rate,
* codec,
* bitrate,
* measured decode speed.

Proxy options:

* 360p,
* 540p,
* 720p.

Proxy codec options should prioritize fast decoding.

Store proxy metadata in the project file.

The system must always use:

* proxy media for preview when enabled,
* original media for final export.

Provide:

* Generate Proxy,
* Cancel Proxy Generation,
* Delete Proxy,
* Relink Proxy,
* Use Original,
* Use Proxy.

Proxy generation should run outside the UI thread.

Show:

* progress,
* elapsed time,
* proxy size,
* cancellation status,
* error messages.

---

# 21. Video Playback Architecture

Use a multistage video pipeline.

```text
Demux Thread
    ↓
Compressed Packet Queue
    ↓
Decode Thread
    ↓
Decoded Frame Queue
    ↓
Processing Scheduler
    ↓
Processed Frame Queue
    ↓
Qt Preview
```

Support:

* play,
* pause,
* stop,
* seek,
* frame step forward,
* frame step backward where feasible,
* loop,
* playback speed,
* proxy switching,
* dropped-frame tracking.

Do not decode on the UI thread.

Do not allow stale frames from an earlier seek request to appear after a new seek.

Use a generation or sequence identifier to invalidate stale work.

---

# 22. Timestamp Handling

Do not represent all timestamps only as floating-point seconds.

Create rational time-base handling.

Example:

```cpp
struct Rational {
    std::int64_t numerator;
    std::int64_t denominator;
};

class MediaTime {
public:
    MediaTime(std::int64_t value, Rational timeBase);

    [[nodiscard]] double seconds() const noexcept;
    [[nodiscard]] MediaTime rescale(Rational destination) const;

private:
    std::int64_t value_;
    Rational timeBase_;
};
```

Use FFmpeg time-base conversion functions where appropriate.

Track:

* presentation timestamp,
* decode timestamp,
* stream time base,
* playback clock.

---

# 23. Frame Cache

Implement an LRU frame cache.

Use:

* `std::unordered_map`,
* `std::list`,
* explicit memory accounting.

The cache may store:

* decoded frames,
* processed preview frames,
* generated thumbnails.

Requirements:

* configurable memory budget,
* O(1) expected lookup,
* least-recently-used eviction,
* thread-safe access,
* cache clear,
* cache statistics.

Display:

* cache hits,
* cache misses,
* hit ratio,
* allocated bytes,
* current entry count,
* eviction count.

---

# 24. Thumbnail Generation

Generate thumbnails for video navigation.

Requirements:

* background processing,
* low-priority tasks,
* cancellation,
* frame cache,
* bounded memory,
* configurable interval.

Do not generate every thumbnail at full resolution.

---

# 25. Undo and Redo

Implement undo and redo using the Command pattern.

Support:

* exposure changes,
* contrast changes,
* curve edits,
* LUT loading,
* LUT strength,
* reset operations,
* preset loading.

Continuous slider movement should be merged into one meaningful undo step.

---

# 26. Preset System

Allow users to save and load grading presets.

Store:

* exposure,
* contrast,
* saturation,
* vibrance,
* temperature,
* tint,
* highlights,
* shadows,
* gamma,
* lift,
* gain,
* offset,
* curves,
* LUT path,
* LUT intensity,
* preview settings.

Use JSON.

Validate preset format.

Ignore unknown future-compatible fields safely where appropriate.

---

# 27. Image Export

Support:

* PNG,
* JPEG,
* TIFF,
* optionally EXR.

Export controls:

* output path,
* quality,
* bit depth where supported,
* resize,
* overwrite confirmation.

Export must always use full-resolution processing.

Do not use the draft preview result for final output.

---

# 28. Video Export

Use FFmpeg libraries directly.

Support initially:

* H.264 in MP4,
* configurable CRF,
* configurable bitrate,
* original resolution,
* custom resolution,
* source frame rate,
* custom frame rate.

Export pipeline:

```text
Original Video
    ↓
Decode
    ↓
CPU Color Processing
    ↓
Encode
    ↓
Mux
    ↓
Output Video
```

Support:

* progress,
* estimated completion percentage,
* processed-frame count,
* export FPS,
* cancellation,
* clear errors,
* temporary-file cleanup.

Use original media rather than proxies during export.

---

# 29. Performance Dashboard

Display live performance metrics.

Include:

* preview FPS,
* average processing time,
* current processing time,
* 95th percentile processing time,
* video decode time,
* frame queue depth,
* task queue depth,
* active worker count,
* frame cache usage,
* frame pool memory,
* dropped frames,
* scope processing time,
* selected backend,
* selected preview quality,
* input resolution,
* processing resolution.

Use a rolling sample window such as the most recent 120 frames.

---

# 30. Benchmarking

Create a repeatable benchmark suite.

Benchmark inputs:

* 1280 × 720 image,
* 1920 × 1080 image,
* 3840 × 2160 image,
* 1080p video sample,
* 4K video sample where available.

Benchmark operations:

* exposure,
* contrast,
* saturation,
* combined grading pipeline,
* curve lookup,
* LUT processing,
* histogram,
* waveform,
* Gaussian blur,
* sharpen.

Benchmark backends:

* scalar,
* single-thread tiled,
* two workers,
* four workers,
* hardware concurrency,
* SSE4.1,
* AVX2.

Record:

* milliseconds per frame,
* frames per second,
* relative speedup,
* memory usage,
* worker count,
* tile size,
* preview resolution,
* CPU model,
* compiler,
* optimization flags.

Run multiple iterations.

Report:

* average,
* minimum,
* maximum,
* standard deviation,
* 95th percentile.

Save results as:

* JSON,
* CSV,
* Markdown.

Never invent results.

---

# 31. Profiling

Use profiling tools to identify actual bottlenecks.

Possible tools:

* Visual Studio Profiler,
* Linux `perf`,
* Intel VTune,
* Tracy,
* Valgrind Callgrind.

Investigate:

* unnecessary frame copies,
* repeated allocations,
* cache misses,
* lock contention,
* queue waiting,
* load imbalance,
* inefficient image layout,
* redundant color conversion,
* slow scope calculation,
* synchronous UI updates.

Document at least five measured optimizations.

For every optimization record:

1. original behavior,
2. profiler evidence,
3. change made,
4. before measurement,
5. after measurement,
6. trade-offs.

---

# 32. Debugging and Diagnostics

Implement structured logging.

Log:

* application startup,
* dependency versions,
* CPU feature detection,
* selected SIMD backend,
* thread-pool initialization,
* opened media properties,
* FFmpeg errors,
* frame queue state warnings,
* proxy generation,
* export state,
* memory pressure,
* processing exceptions.

Do not generate excessive per-pixel logs.

Include a diagnostics window showing:

* Qt version,
* OpenCV version,
* FFmpeg version,
* compiler,
* operating system,
* CPU core count,
* supported SIMD features,
* selected backend,
* memory limits,
* queue capacities.

---

# 33. Error Handling

Create clear error categories.

Examples:

* `FileOpenError`
* `UnsupportedFormatError`
* `ImageDecodeError`
* `VideoDecodeError`
* `VideoEncodeError`
* `LutParseError`
* `InvalidParameterError`
* `OutOfMemoryError`
* `ProcessingCancelledError`

Do not silently ignore failures.

Show user-friendly messages in the interface.

Preserve technical details in logs.

---

# 34. Testing Strategy

## Unit tests

Test:

* exposure formula,
* contrast formula,
* saturation formula,
* gamma behavior,
* temperature conversion,
* curve interpolation,
* LUT parsing,
* LUT interpolation,
* timestamp conversion,
* tile generation,
* queue behavior,
* thread pool,
* frame pool,
* LRU cache,
* CPU feature detection.

## Correctness tests

Compare:

* scalar against multithreaded output,
* scalar against SSE output,
* scalar against AVX2 output.

Calculate:

* maximum absolute difference,
* mean absolute difference,
* RMSE,
* PSNR.

Define numerical tolerance.

## Integration tests

Test:

* image load to processing to save,
* video decode to process,
* proxy generation,
* video export,
* preset save and load,
* repeated media loading.

## Concurrency tests

Test:

* multiple producers and consumers,
* queue closure,
* stop requests,
* cancellation while waiting,
* thread-pool shutdown,
* rapid seeking,
* shutdown during decoding,
* cancellation during proxy generation,
* cancellation during export.

## Stress tests

Test:

* repeated 4K image processing,
* thousands of parameter changes,
* repeated video open and close,
* repeated seeks,
* long export cancellation,
* low-memory configuration,
* cache eviction under pressure.

---

# 35. Sanitizers and Static Analysis

Add CMake options:

```text
ENABLE_ASAN
ENABLE_UBSAN
ENABLE_TSAN
ENABLE_LSAN
ENABLE_CLANG_TIDY
ENABLE_TESTS
ENABLE_BENCHMARKS
ENABLE_WARNINGS_AS_ERRORS
```

Provide presets for:

* Debug,
* Release,
* ASan,
* UBSan,
* TSan,
* Benchmark.

Do not combine incompatible sanitizers.

---

# 36. Compiler Warnings

For GCC and Clang, enable warnings similar to:

```text
-Wall
-Wextra
-Wpedantic
-Wconversion
-Wsign-conversion
-Wshadow
-Wnon-virtual-dtor
-Wold-style-cast
-Woverloaded-virtual
-Wnull-dereference
-Wdouble-promotion
-Wformat=2
```

Resolve warnings rather than suppressing them globally.

---

# 37. Project Architecture

Use modules such as:

## Core

* frame representation,
* timestamps,
* errors,
* configuration,
* application state.

## UI

* main window,
* viewport,
* adjustment panels,
* scope panels,
* performance dashboard.

## Processing

* processing graph,
* operations,
* scalar backend,
* multithreaded backend,
* SIMD backend.

## Media

* image reader,
* image writer,
* FFmpeg decoder,
* FFmpeg encoder,
* proxy manager.

## Threading

* bounded queue,
* thread pool,
* cancellation,
* task metrics.

## Memory

* frame pool,
* LRU cache,
* memory budget.

## Scopes

* histogram,
* waveform,
* RGB parade.

## Diagnostics

* logging,
* metrics,
* profiler hooks,
* hardware information.

Do not place processing logic inside Qt widgets.

---

# 38. Suggested Repository Structure

```text
ColorCore/
├── CMakeLists.txt
├── CMakePresets.json
├── AGENTS.md
├── README.md
├── LICENSE
├── cmake/
│   ├── Dependencies.cmake
│   ├── CompilerWarnings.cmake
│   ├── Sanitizers.cmake
│   └── StaticAnalysis.cmake
├── apps/
│   └── desktop/
│       ├── main.cpp
│       ├── MainWindow.cpp
│       ├── MainWindow.hpp
│       ├── PreviewWidget.cpp
│       └── PreviewWidget.hpp
├── include/colorcore/
│   ├── core/
│   ├── processing/
│   ├── media/
│   ├── threading/
│   ├── memory/
│   ├── scopes/
│   ├── export/
│   └── diagnostics/
├── src/
│   ├── core/
│   ├── processing/
│   ├── media/
│   ├── threading/
│   ├── memory/
│   ├── scopes/
│   ├── export/
│   └── diagnostics/
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── concurrency/
│   └── stress/
├── benchmarks/
│   ├── ProcessingBenchmarks.cpp
│   ├── ThreadingBenchmarks.cpp
│   ├── SimdBenchmarks.cpp
│   └── ScopeBenchmarks.cpp
├── assets/
│   ├── images/
│   ├── videos/
│   ├── luts/
│   └── test_patterns/
├── docs/
│   ├── PROJECT_SPEC.md
│   ├── ARCHITECTURE.md
│   ├── COLOR_PIPELINE.md
│   ├── THREADING_MODEL.md
│   ├── MEMORY_MODEL.md
│   ├── PERFORMANCE_REPORT.md
│   ├── DEBUGGING_REPORT.md
│   └── TEST_STRATEGY.md
└── scripts/
    ├── run_benchmarks.py
    ├── compare_images.py
    └── generate_test_media.py
```

---

# 39. Development Milestones

## Milestone 1 — Application foundation

Implement:

* C++20 CMake project,
* Qt 6 main window,
* image viewport,
* PNG and JPEG loading,
* aspect-ratio-preserving display,
* logging,
* compiler warnings,
* GoogleTest integration.

Acceptance criteria:

* project builds,
* tests run through CTest,
* image loads and displays,
* resizing preserves aspect ratio,
* errors are reported clearly.

Do not add video, SIMD, LUTs, or scopes yet.

---

## Milestone 2 — Scalar color pipeline

Implement:

* floating-point frame representation,
* exposure,
* contrast,
* saturation,
* gamma,
* grayscale,
* UI controls,
* reset buttons,
* before-and-after comparison.

Acceptance criteria:

* output is correct,
* UI remains responsive for normal images,
* processing logic remains outside Qt widgets,
* unit tests validate formulas.

---

## Milestone 3 — Frame pool and processing graph

Implement:

* reusable frame pool,
* explicit memory accounting,
* modular processing operations,
* enable and disable operations,
* processing graph,
* allocation metrics.

Acceptance criteria:

* buffers are reused,
* no unnecessary full-frame allocations during repeated adjustments,
* processing output remains deterministic.

---

## Milestone 4 — Thread pool and tiled processing

Implement:

* persistent thread pool,
* bounded task queue,
* tile generation,
* multithreaded processing backend,
* configurable worker count,
* cancellation,
* timing metrics.

Acceptance criteria:

* scalar and multithreaded output match,
* clean shutdown,
* no data races,
* no thread creation per frame.

---

## Milestone 5 — SIMD backend

Implement:

* CPU feature detection,
* SSE4.1 exposure and contrast,
* AVX2 exposure, contrast, and saturation,
* automatic backend selection,
* scalar fallback,
* correctness tests,
* benchmarks.

Acceptance criteria:

* application runs on unsupported CPUs using scalar fallback,
* output matches reference within tolerance,
* benchmark results are recorded.

---

## Milestone 6 — Curves

Implement:

* master RGB curve,
* per-channel curves,
* interpolation,
* lookup-table generation,
* curve editor,
* undo and redo.

Acceptance criteria:

* identity curve changes nothing,
* control points remain valid,
* curve output is smooth.

---

## Milestone 7 — LUT support

Implement:

* `.cube` parser,
* 1D LUT,
* 3D LUT,
* trilinear interpolation,
* strength control,
* validation tests.

Acceptance criteria:

* identity LUT preserves output,
* malformed files fail safely,
* output matches reference examples.

---

## Milestone 8 — Histogram and scopes

Implement:

* luminance histogram,
* RGB histogram,
* waveform,
* RGB parade,
* reduced-resolution analysis,
* configurable refresh rate,
* scalar and multithreaded implementations.

Acceptance criteria:

* scopes remain responsive on ordinary hardware,
* analysis does not block the UI,
* histogram totals are correct.

---

## Milestone 9 — FFmpeg video decoding

Implement:

* demuxing,
* decoding,
* pixel conversion,
* packet queue,
* decoded-frame queue,
* playback,
* pause,
* seek,
* frame stepping,
* timing metrics.

Acceptance criteria:

* UI remains responsive,
* queues remain bounded,
* stale frames do not appear after seeking,
* shutdown is clean.

---

## Milestone 10 — Proxy workflow

Implement:

* proxy recommendation,
* 360p, 540p, and 720p proxy generation,
* background processing,
* cancellation,
* original/proxy switching,
* proxy metadata.

Acceptance criteria:

* original media is preserved,
* proxy is used only for preview,
* export continues to use original media.

---

## Milestone 11 — Image and video export

Implement:

* processed image export,
* H.264 video export,
* progress,
* cancellation,
* configurable export settings,
* validation.

Acceptance criteria:

* exported media includes grading operations,
* cancellation cleans temporary state,
* exported files open correctly.

---

## Milestone 12 — Profiling and hardening

Complete:

* sanitizer builds,
* stress tests,
* static analysis,
* benchmark suite,
* profiling report,
* debugging report,
* architecture documentation,
* polished README,
* demonstration video.

Acceptance criteria:

* no known critical leaks,
* no known data races,
* tests pass,
* performance results are reproducible,
* all claims are evidence-based.

---

# 40. README Requirements

The README must include:

1. project overview,
2. screenshots,
3. demo video,
4. feature list,
5. architecture diagram,
6. CPU processing pipeline,
7. threading model,
8. memory-management strategy,
9. proxy workflow,
10. supported hardware,
11. dependencies,
12. build instructions,
13. test instructions,
14. sanitizer instructions,
15. benchmark instructions,
16. measured results,
17. known limitations,
18. future work.

Do not use vague phrases such as “blazing fast.”

Use actual measured numbers.

---

# 41. Documentation Requirements

Create the following documents.

## `ARCHITECTURE.md`

Explain:

* modules,
* ownership,
* data flow,
* thread responsibilities,
* error propagation,
* application shutdown.

## `COLOR_PIPELINE.md`

Explain:

* color operation order,
* formulas,
* working representation,
* clamping,
* LUT placement,
* precision.

## `THREADING_MODEL.md`

Explain:

* UI thread,
* decoding thread,
* worker pool,
* export thread,
* queue ownership,
* cancellation,
* shutdown order.

## `MEMORY_MODEL.md`

Explain:

* frame ownership,
* buffer reuse,
* frame pool,
* LRU cache,
* queue memory,
* memory limits.

## `PERFORMANCE_REPORT.md`

Include:

* hardware,
* compiler,
* flags,
* benchmark inputs,
* backends,
* thread counts,
* results,
* graphs,
* optimizations.

## `DEBUGGING_REPORT.md`

Document at least five genuine bugs.

For each bug include:

* symptom,
* root cause,
* debugging tool,
* fix,
* regression test.

---

# 42. Coding Standards

Follow these rules:

* use modern C++20,
* use `std::filesystem` for file paths,
* use `std::chrono` for durations,
* use scoped enums,
* use `[[nodiscard]]` where useful,
* use `const` correctly,
* avoid global mutable state,
* avoid giant classes,
* avoid owning raw pointers,
* prefer composition,
* isolate platform-specific code,
* do not use macros for ordinary constants,
* avoid magic numbers,
* document ownership clearly,
* handle all meaningful errors,
* maintain testable modules.

---

# 43. Performance Rules

Never:

* allocate large image buffers for every frame,
* create threads for every frame,
* decode video on the UI thread,
* calculate full-resolution scopes unnecessarily,
* allow unbounded queues,
* copy frames without measuring the cost,
* process 4K previews at full resolution by default,
* use proxies for final export,
* assume AVX2 exists,
* update every UI metric every millisecond,
* perform expensive logging per pixel or per frame.

Always:

* reuse buffers,
* use preview downscaling,
* use bounded queues,
* use runtime backend selection,
* preserve scalar fallback,
* measure before optimizing,
* validate optimized output against the scalar reference.

---

# 44. Final Demonstration

Create a four-minute technical demo.

Show:

1. application launch on an ordinary laptop,
2. image loading,
3. exposure and contrast adjustment,
4. RGB curve editing,
5. LUT loading,
6. histogram and waveform,
7. switching between scalar, multithreaded, and SIMD backends,
8. measured processing times,
9. video loading,
10. proxy generation,
11. smooth proxy playback,
12. processed video preview,
13. final export using original media,
14. benchmark report,
15. sanitizer and test results,
16. architecture overview.

Show the laptop specifications in the video.

---

# 45. Resume-Quality Project Outcome

After the project is complete, the implementation should provide honest evidence for statements such as:

* Developed a CPU-optimized image and video color-grading engine in C++20 using OpenCV, FFmpeg, Qt, multithreading, and SIMD acceleration.
* Designed a bounded producer-consumer video pipeline with persistent worker threads, frame cancellation, proxy playback, and deterministic resource cleanup.
* Implemented scalar, tiled multithreaded, SSE, and AVX2 processing backends for color transformations and validated numerical consistency through automated image-difference tests.
* Reduced preview latency and memory consumption through reusable frame pools, bounded queues, resolution-aware scopes, LRU caching, and adaptive preview quality.
* Implemented RGB curves, 1D and 3D `.cube` LUT processing, histograms, waveform monitors, and RGB parade visualizations.
* Profiled and debugged memory, concurrency, and performance issues using sanitizers and CPU profiling tools.

Use only measured performance figures in the final resume.

---

# 46. Instructions for the Coding Assistant

Before changing code:

1. Read `AGENTS.md`.
2. Read this specification.
3. Read the current milestone document.
4. Inspect the existing repository.
5. Identify what is already complete.

During implementation:

* implement one milestone only,
* keep the project compilable,
* do not generate placeholders disguised as completed features,
* do not add unnecessary dependencies,
* add tests with each module,
* preserve architecture boundaries,
* run formatting and static analysis,
* measure before optimizing.

After implementation:

1. configure the project,
2. build it,
3. run all tests,
4. fix failures,
5. summarize changed files,
6. list commands executed,
7. report test output,
8. report limitations,
9. state the next recommended milestone.

Begin with Milestone 1 only.

Do not implement video, multithreading, SIMD, curves, LUTs, scopes, proxies, or export until the application foundation is compiling and tested.
