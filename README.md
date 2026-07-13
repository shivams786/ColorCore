# ColorCore

ColorCore is a CPU-first desktop color-grading application written in C++20. I built it as a systems-heavy portfolio project focused on the kind of work behind creative media software: image processing, video decode/export, Qt desktop UI, bounded threading, SIMD fallbacks, testing, diagnostics, and measured performance.

The goal was not to clone Premiere Pro or Lightroom. The goal was to build a serious, inspectable C++ application that runs on ordinary laptop hardware without CUDA, Vulkan, cloud services, paid APIs, or a dedicated GPU.

## Why This Project Exists

Creative tools are a good test of engineering judgment. They touch UI responsiveness, memory ownership, codecs, image math, background work, CPU feature detection, and honest performance measurement. ColorCore was built around those constraints:

- keep pixel processing on the CPU;
- keep the UI responsive while media work happens elsewhere;
- preserve a scalar correctness path before adding threaded or SIMD code;
- bound queues and buffers instead of letting media memory grow forever;
- document what is measured, what is tested, and what is still limited.

## What It Does

- Opens PNG, JPEG, BMP, TIFF, and supported video files.
- Displays images and video frames with aspect ratio preserved.
- Provides fit-to-window, zoom, and drag panning in the preview.
- Applies exposure, contrast, saturation, gamma, grayscale, RGB curves, and `.cube` LUTs.
- Shows luminance/RGB histograms, waveform, and RGB parade scopes.
- Plays video through FFmpeg-backed demux/decode/processing queues.
- Generates 360p, 540p, and 720p proxy media for preview.
- Exports processed still images to PNG, JPEG, TIFF, and EXR where supported.
- Exports graded H.264 MP4 video from original media, not proxy files.
- Reports diagnostics for hardware, dependencies, queues, memory, and SIMD support.
- Runs GoogleTest suites through CTest.

## Engineering Highlights

- **C++20 and RAII:** FFmpeg contexts, frames, packets, scalers, processing frames, and worker state are owned by small explicit types rather than raw lifetime management.
- **Qt 6 Widgets UI:** the desktop layer owns presentation and user interaction, while OpenCV, FFmpeg, and processing logic stay in separate modules.
- **CPU color pipeline:** the processing graph uses RGBA32F frames and keeps scalar processing as the reference implementation.
- **Threading model:** video playback uses persistent `std::jthread` workers and bounded queues instead of spawning a thread per frame.
- **SIMD fallback:** SSE4.1 and AVX2 paths are selected only after runtime CPU feature checks; unsupported machines fall back to scalar code.
- **Memory discipline:** frame pools, reusable processing workspaces, bounded media queues, and export-scoped buffers avoid unbounded growth.
- **Testing:** unit, concurrency, export, diagnostics, and stress tests are registered with CTest.
- **Documentation:** architecture, threading, memory, color pipeline, performance, debugging, and test strategy notes live under `docs/`.

## Measured Results

Latest Release benchmark run:

- CPU: 12th Gen Intel Core i5-12450H
- Compiler: GCC 16.1.0
- Backend comparison: scalar versus 4-worker tiled scalar
- Operation: full grading pipeline

| Input | Scalar avg | 4-worker tiled avg | Speedup |
| --- | ---: | ---: | ---: |
| 1280 x 720 | 54.0977 ms/frame | 47.2517 ms/frame | 1.1449x |
| 1920 x 1080 | 271.0302 ms/frame | 110.8863 ms/frame | 2.4442x |
| 3840 x 2160 | 989.9291 ms/frame | 452.8017 ms/frame | 2.1862x |

Full benchmark output is stored in:

- [benchmark-results/processing_benchmarks.md](benchmark-results/processing_benchmarks.md)
- [benchmark-results/processing_benchmarks.csv](benchmark-results/processing_benchmarks.csv)
- [benchmark-results/processing_benchmarks.json](benchmark-results/processing_benchmarks.json)

## Verification Snapshot

The latest local verification built and tested the project in MSYS2 UCRT64:

- Release build: passed
- warnings-as-errors build: passed
- CTest suites: 7/7 passed
- Test areas: media, processing, memory, threading, diagnostics, export, stress

Sanitizer and clang-tidy presets are present, but the latest MSYS2 environment did not have the required sanitizer runtimes or `clang-tidy` executable installed.

## Architecture

```mermaid
flowchart LR
    UI["Qt Desktop UI"] --> Media["colorcore_media"]
    UI --> Processing["colorcore_processing"]
    UI --> Scopes["colorcore_scopes"]
    UI --> Export["colorcore_export"]
    UI --> Diagnostics["colorcore_diagnostics"]
    Export --> Media
    Export --> Processing
    Processing --> Threading["colorcore_threading"]
    Scopes --> Threading
    Memory["colorcore_memory"] --> Processing
```

Main modules:

- `colorcore_core`: shared error and result types.
- `colorcore_media`: OpenCV image loading, FFmpeg video metadata, playback sessions, proxy generation, and source selection.
- `colorcore_processing`: frame representation, scalar formulas, curves, LUTs, SIMD backends, and processing graph.
- `colorcore_threading`: persistent worker pool, tile generation, and bounded producer-consumer queue.
- `colorcore_memory`: reusable frame pool and memory accounting.
- `colorcore_scopes`: histogram, waveform, RGB parade, and reduced-resolution analysis.
- `colorcore_export`: processed image export and original-media H.264 MP4 export.
- `colorcore_diagnostics`: structured logging, hardware info, dependency versions, and CPU feature detection.
- `colorcore_desktop`: Qt application shell, preview widget, controls, menus, and dialogs.

More detail:

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- [docs/COLOR_PIPELINE.md](docs/COLOR_PIPELINE.md)
- [docs/THREADING_MODEL.md](docs/THREADING_MODEL.md)
- [docs/MEMORY_MODEL.md](docs/MEMORY_MODEL.md)

## Color Pipeline

ColorCore converts decoded RGBA8 image and video data into RGBA32F processing frames. Operations are applied in this order:

1. Exposure
2. Contrast
3. Curves
4. Saturation
5. LUT
6. Gamma
7. Grayscale

Intermediate operations do not clamp after every step. Clamping happens when converting back to RGBA8 for preview or non-floating-point export formats. EXR export writes processed RGB channels as 32-bit floating-point data when the installed OpenCV build supports OpenEXR.

## Video Pipeline

Video playback is built around bounded queues:

| Queue | Default capacity |
| --- | ---: |
| Compressed packets | 32 |
| Decoded frames | 6 |
| Processed preview frames | 3 |

The media layer owns FFmpeg demuxing and decoding. The UI drains the newest preview frame and ignores stale generations after seeks. Proxy media can be used for preview, but export source selection remains pinned to the original media path.

## Dependencies

- CMake 3.24 or newer
- C++20 compiler
- Qt 6 Widgets
- OpenCV with `core`, `imgcodecs`, and `imgproc`
- FFmpeg libraries: `libavformat`, `libavcodec`, `libavutil`, and `libswscale`
- GoogleTest when `COLORCORE_ENABLE_TESTS=ON`

No CUDA, Vulkan, web framework, cloud service, paid API, or authentication system is required.

## Build

If dependencies are available in normal CMake search paths:

```powershell
cmake --preset debug
cmake --build --preset debug
```

If dependencies live elsewhere:

```powershell
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -DCOLORCORE_ENABLE_TESTS=ON -DCMAKE_PREFIX_PATH="C:/Qt/6.x/msvcXXXX_64;C:/opencv/build;C:/path/to/gtest"
cmake --build build/debug --config Debug
```

For Visual Studio generators, omit `CMAKE_BUILD_TYPE` during configure and pass the configuration during build and test.

## Run

After building, run `colorcore_desktop` from the build directory.

Useful UI paths:

- `File > Open Image...`
- `File > Open Video...`
- `File > Save Processed Image...`
- `File > Export Video...`
- `Help > Diagnostics`
- `Help > Hardware Information`

## Test

```powershell
ctest --preset debug
```

Or:

```powershell
ctest --test-dir build/debug --build-config Debug --output-on-failure
```

## Benchmarks

```powershell
cmake --preset benchmark
cmake --build --preset benchmark --target colorcore_processing_benchmarks
.\build\benchmark\colorcore_processing_benchmarks.exe
```

The benchmark executable writes CSV, JSON, and Markdown results under `benchmark-results/`.

## Sanitizers and Static Analysis

Available presets:

```powershell
cmake --preset asan
cmake --build --preset asan
ctest --preset asan
```

Use `ubsan` or `tsan` in place of `asan` for the other sanitizer presets.

Run clang-tidy where available:

```powershell
cmake --preset clang-tidy
cmake --build --preset clang-tidy
```

The CMake configuration validates sanitizer runtime availability and fails early with a clear message if the selected toolchain cannot link the requested sanitizer.

## Demo and Screenshots

A four-minute technical demo script is included in [docs/DEMO_SCRIPT.md](docs/DEMO_SCRIPT.md). A recorded demo video and screenshots are not checked into this repository yet, so this README avoids broken media links.

## Known Limitations

This is a portfolio-grade editor core, not a finished commercial color tool. Current limitations are intentionally listed here:

- Only 8-bit grayscale, RGB/BGR, and RGBA/BGRA-like decoded images are supported.
- Video decoding depends on the formats and codecs available in the installed FFmpeg build.
- Video playback is video-only; audio playback and sync are not implemented.
- Video export is video-only; source audio tracks are not muxed into the output MP4.
- H.264 export depends on an FFmpeg build with an available H.264 encoder.
- EXR export depends on the installed OpenCV build having an enabled OpenEXR writer.
- Video preview processing is not yet backed by reusable video frame-pool buffers.
- H.264/YUV420P export normalizes odd output dimensions to even dimensions.
- Proxy metadata is session-local; persistent project-file storage is not implemented.
- No original-versus-proxy decode-speed benchmark is published yet.
- Curve evaluation is correct but not yet optimized with cached per-frame LUTs in the live preview path.
- ASan, UBSan, TSan, and clang-tidy could not be run in the latest MSYS2 verification because the required runtimes/tools were not installed.
- A demo script exists, but a recorded demo video is not stored in the repo yet.

## Future Work

- Add audio muxing to video export.
- Add persistent project files for proxy metadata and edit state.
- Add reusable preview video frame-pool buffers.
- Optimize and benchmark AVX2 paths more deeply.
- Run sanitizer and clang-tidy gates on a toolchain with the required runtimes.
- Record and publish the technical demo video.
