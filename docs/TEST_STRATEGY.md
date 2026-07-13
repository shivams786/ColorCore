# ColorCore Test Strategy

This document reflects the implementation through Milestone 12.

## Current Automated Tests

The `colorcore_media_tests` executable covers the image loader and video media layer:

- successful PNG loading,
- successful JPEG loading,
- successful BMP loading,
- successful TIFF loading,
- dimension extraction,
- source bit-depth and channel metadata,
- missing-file error reporting,
- unsupported-extension error reporting,
- empty image rejection,
- video rational and timestamp conversion,
- stale generation detection,
- corrupted video error reporting,
- missing-video-stream error reporting,
- invalid playback queue configuration,
- self-contained FFmpeg decode to processed preview frames,
- end-of-stream handling,
- repeated seek generation invalidation,
- clean playback-session shutdown,
- proxy recommendation,
- aspect-preserving proxy dimensions,
- original/proxy preview selection,
- export source selection that preserves original media,
- FFmpeg proxy generation from self-contained test media,
- proxy metadata,
- proxy relinking,
- proxy deletion,
- repeated proxy generation,
- cancellation cleanup for partial proxy output,
- background proxy job completion.

The `colorcore_export_tests` executable covers the export layer:

- processed PNG image export,
- processed EXR image export when the OpenCV EXR writer is available,
- image export dimension resizing,
- image overwrite rejection,
- invalid image output path rejection,
- H.264 MP4 export from self-contained raw test media,
- exported video reopening through the FFmpeg metadata reader,
- expected exported frame count,
- export progress completion reporting,
- export cancellation cleanup for temporary video output,
- invalid video output path rejection,
- video overwrite rejection,
- proxy preview selection that still exports original media.

The `colorcore_diagnostics_tests` executable covers:

- hardware summary collection,
- OpenCV and FFmpeg dependency-version reporting.

The `colorcore_stress_tests` executable covers bounded hardening scenarios:

- repeated parameter changes with processing workspace reuse,
- large-frame processing without workspace growth across runs,
- repeated video open/close shutdown,
- repeated video export cancellation cleanup.

Tests are registered with CTest from `CMakeLists.txt`.

The `colorcore_processing_tests` executable covers the scalar processing pipeline:

- exposure stop formula,
- contrast pivot formula,
- saturation using Rec. 709 luminance coefficients,
- gamma behavior for positive, zero, and negative values,
- luminance grayscale conversion,
- identity parameter preservation,
- invalid gamma reporting,
- deterministic repeated processing,
- processing workspace buffer reuse for repeated same-size processing.

The `colorcore_memory_tests` executable covers reusable frame ownership:

- frame allocation inside a memory budget,
- reuse after release,
- over-budget rejection,
- trimming available frames,
- safe frame return after the pool object itself is destroyed.

The `colorcore_threading_tests` executable covers concurrency foundations:

- bounded queue push/pop ordering,
- bounded queue move-only value support,
- close waking a blocked consumer,
- stop-token cancellation for a blocked producer,
- full-queue `tryPush` behavior,
- submitted task execution,
- exception propagation through futures,
- rejection after stop request,
- idle waiting,
- edge tile generation,
- exact tile pixel coverage.

Processing tests also compare multithreaded scalar output against the scalar graph on tiled input.

SIMD tests cover:

- automatic fallback when no SIMD features are available,
- explicit unsupported backend fallback,
- CPU feature detection smoke testing,
- conditional SSE4.1 and AVX2 correctness comparisons when the host CPU reports support.

Curve tests cover:

- identity curve behavior,
- duplicate x-coordinate rejection,
- point ordering validation,
- lookup-table generation,
- master plus per-channel application,
- undo and redo history.

LUT tests cover:

- identity 1D LUT parsing and application,
- strength blending,
- identity 3D LUT parsing and trilinear application,
- incomplete data rejection,
- malformed directive rejection,
- non-default domain mapping.

Scope tests cover:

- total histogram sample count,
- known solid-color channel placement,
- grayscale ramp binning,
- scalar versus threaded histogram equality,
- waveform raster bounds,
- RGB parade channel placement,
- decoded video frame conversion into scope analysis,
- cancellation error reporting.

## Sanitizer and Static-Analysis Status

The project has CMake options and presets for ASan, UBSan, TSan, LSAN, and clang-tidy. Milestone 12 added configure-time sanitizer runtime validation.

In the MSYS2 UCRT64 environment used for this pass:

- ASan configure fails clearly because the toolchain cannot link the AddressSanitizer runtime.
- UBSan configure fails clearly because the toolchain cannot link the UndefinedBehaviorSanitizer runtime.
- TSan configure fails clearly because the toolchain cannot link the ThreadSanitizer runtime.
- `clang-tidy` is not installed, so static analysis was not run.
- `clang-format` 22.1.4 is installed and was run on the C++ files touched in Milestone 12.

## Current Manual Checks

After the project can be configured on a machine with CMake, Qt 6, OpenCV, and GoogleTest installed:

1. Launch `colorcore_desktop`.
2. Open a PNG image.
3. Open a JPEG image.
4. Open a BMP image.
5. Open a TIFF image.
6. Resize the main window and verify the preview preserves aspect ratio.
7. Use toolbar zoom, mouse-wheel zoom, and drag panning while zoomed.
8. Switch scalar, multithreaded, SSE4.1, AVX2, and automatic preview backends.
9. Move exposure, contrast, saturation, and gamma controls and verify the preview updates after the short debounce.
10. Toggle grayscale and before/after comparison.
11. Use individual reset buttons and Reset All.
12. Verify histogram, waveform, and RGB parade update after adjustments.
13. Try each scope bin count, scale mode, refresh mode, and analysis resolution.
14. Open a supported video file.
15. Play, pause, stop, seek by restarting playback, step a frame, and toggle loop playback.
16. Watch packet, decoded-frame, preview-frame, dropped-frame, generation, decode-time, and scope metrics update.
17. Generate a proxy, watch progress, switch between original and proxy preview, relink a proxy, delete it, and cancel a generation.
18. Save a processed still image as PNG, JPEG, TIFF, and EXR when the OpenCV EXR writer is available.
19. Export a processed MP4 from original media while proxy preview is enabled and verify the exported video opens.
20. Cancel a video export and verify no temporary output remains.
21. Try an unsupported file and verify the error dialog, status bar, recent error panel, and log entry are clear.

## Future Test Areas

Later hardening work on a toolchain with sanitizer runtimes should run ASan/UBSan/TSan tests, add long-running playback/export stress tests, and add larger fixed-media benchmark fixtures.
