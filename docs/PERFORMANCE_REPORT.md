# ColorCore Performance Report

This report reflects the Milestone 12 benchmark run.

## Current Status

The benchmark harness was run in a Release MSYS2 UCRT64 environment and wrote:

- `benchmark-results/processing_benchmarks.csv`
- `benchmark-results/processing_benchmarks.json`
- `benchmark-results/processing_benchmarks.md`

The UI reports live scope timing for the current analysis request, video decode timing/queue depths for the active playback session, proxy-generation progress, and video export progress/export FPS. These are live diagnostics, not the benchmark results below.

## Environment

- CPU: 12th Gen Intel(R) Core(TM) i5-12450H
- Logical cores: 12
- Compiler: GCC 16.1.0
- Build type: Release
- OpenCV: 4.13.0
- FFmpeg libavutil: 8.1.1

## Benchmark Inputs

- 1280 x 720 RGBA32F synthetic frame, 5 measured iterations
- 1920 x 1080 RGBA32F synthetic frame, 3 measured iterations
- 3840 x 2160 RGBA32F synthetic frame, 2 measured iterations

Each benchmark performs one warmup run before recording measurements.

## Selected Results

| Input | Operation | Backend | Avg ms | FPS | Speedup |
| --- | --- | --- | ---: | ---: | ---: |
| 1280 x 720 | full grading pipeline | scalar | 54.0977 | 18.4851 | 1.0000 |
| 1280 x 720 | full grading pipeline | 4-worker tiled scalar | 47.2517 | 21.1633 | 1.1449 |
| 1920 x 1080 | full grading pipeline | scalar | 271.0302 | 3.6896 | 1.0000 |
| 1920 x 1080 | full grading pipeline | 4-worker tiled scalar | 110.8863 | 9.0182 | 2.4442 |
| 3840 x 2160 | full grading pipeline | scalar | 989.9291 | 1.0102 | 1.0000 |
| 3840 x 2160 | full grading pipeline | 4-worker tiled scalar | 452.8017 | 2.2085 | 2.1862 |
| 1280 x 720 | histogram | scalar | 2.5878 | 386.4256 | 1.0000 |
| 1280 x 720 | histogram | 2-worker threaded | 1.3353 | 748.9066 | 1.9380 |
| 1920 x 1080 | histogram | scalar | 2.6715 | 374.3169 | 1.0000 |
| 1920 x 1080 | histogram | 2-worker threaded | 1.4296 | 699.4801 | 1.8687 |
| 3840 x 2160 | histogram | scalar | 3.3135 | 301.7957 | 1.0000 |
| 3840 x 2160 | histogram | 2-worker threaded | 1.9013 | 525.9698 | 1.7428 |

## Profiling Findings

The first Milestone 12 benchmark run showed that `Automatic` selected the explicit AVX2 backend on this host and measured poorly for the current implementation. For 3840 x 2160 full-pipeline processing, automatic/AVX2 measured 5234.8946 ms average in the initial run. After changing automatic selection to prefer the currently more stable SSE4.1 path when both SIMD backends are available, automatic measured 1007.0294 ms average on the same benchmark input.

The AVX2 backend remains available explicitly and remains covered by correctness tests. It should not be advertised as faster until its implementation is optimized and remeasured.

## Measured Optimizations

- Tiled scalar processing with 4 workers reduced 1920 x 1080 full-pipeline average time from 271.0302 ms to 110.8863 ms.
- Tiled scalar processing with 4 workers reduced 3840 x 2160 full-pipeline average time from 989.9291 ms to 452.8017 ms.
- Threaded histogram processing reduced 1280 x 720 average time from 2.5878 ms to 1.3353 ms.
- Threaded histogram processing reduced 1920 x 1080 average time from 2.6715 ms to 1.4296 ms.
- Threaded histogram processing reduced 3840 x 2160 average time from 3.3135 ms to 1.9013 ms.
- Automatic backend selection now avoids the measured-slower AVX2 path by default on hosts that also support SSE4.1.

## Benchmark Harness

`colorcore_processing_benchmarks` is a custom benchmark executable enabled with:

```powershell
cmake -S . -B build/bench -DCMAKE_BUILD_TYPE=Release -DCOLORCORE_ENABLE_TESTS=OFF -DCOLORCORE_ENABLE_BENCHMARKS=ON
cmake --build build/bench --config Release --target colorcore_processing_benchmarks
.\build\bench\colorcore_processing_benchmarks.exe
```

When run, it writes:

- `benchmark-results/processing_benchmarks.csv`
- `benchmark-results/processing_benchmarks.json`
- `benchmark-results/processing_benchmarks.md`

## Backends

The harness currently measures:

- scalar processing,
- automatic backend selection.

Video decode/playback, video export, and original-versus-proxy decode-speed comparisons are not yet part of the benchmark executable. They should be added before publishing video playback, proxy, or export performance claims.

The automatic path selects AVX2, SSE4.1, or scalar according to runtime CPU feature detection.

## Reporting Rule

Do not add performance numbers to this report until they are produced by an actual benchmark run on a named machine/compiler/configuration.
