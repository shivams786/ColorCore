# ColorCore Technical Demo Script

This script is the Milestone 12 plan for a four-minute portfolio recording. The video file itself must be recorded manually on a machine with the desktop UI available.

## Prerequisites

- Build `colorcore_desktop`.
- Build and run `colorcore_processing_benchmarks`.
- Keep `benchmark-results/processing_benchmarks.md` open for the benchmark segment.
- Prepare one PNG/JPEG/BMP/TIFF still image and one supported video file.

## Shot List

1. Launch ColorCore and show the diagnostics dialog with OS, compiler, CPU, Qt, OpenCV, FFmpeg, and SIMD support.
2. Open a still image and resize the window to show aspect-ratio-preserving preview behavior.
3. Use fit, mouse-wheel zoom, and drag panning while zoomed.
4. Switch scalar, threaded, SSE4.1, AVX2, and automatic preview backends where supported.
5. Adjust exposure and contrast, then toggle before/after comparison.
6. Edit RGB curves and show undo/redo.
7. Load a `.cube` LUT, enable it, and adjust LUT strength.
8. Show histogram, waveform, and RGB parade updating after a still-image adjustment.
9. Open a video, show playback controls, queue/decode metrics, processed preview frames, and video-driven scope updates.
10. Generate a proxy, cancel once to show cleanup, generate again, and switch between proxy and original preview.
11. Export a processed still image, including EXR if the local OpenCV build supports it.
12. Export a processed MP4 while proxy preview is enabled, then state that export source selection uses original media.
13. Open `benchmark-results/processing_benchmarks.md` and show measured scalar, threaded, SIMD, and histogram results.
14. Show the CTest result summary and sanitizer/static-analysis status from the documentation.
15. End on the architecture diagram in `docs/ARCHITECTURE.md`.

## Evidence Rules

- Use the measured benchmark results from the local machine being recorded.
- Do not claim fixed playback FPS unless measured during the recording.
- Mention that audio muxing, persistent project files, and long-run sanitizer validation remain limitations.
