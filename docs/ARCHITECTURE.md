# ColorCore Architecture

This document reflects the implementation through Milestone 12.

## Modules

- `colorcore_core` owns shared error and result types.
- `colorcore_diagnostics` owns lightweight structured logging.
- `colorcore_diagnostics` also owns hardware/dependency version collection used by the UI and benchmark reports.
- `colorcore_media` owns image loading, OpenCV interaction, FFmpeg metadata extraction, demux/decode state, video playback sessions, proxy generation, preview/export source selection, and decoded RGBA frame ownership.
- `colorcore_processing` owns floating-point frames, color formulas, and the scalar processing graph.
- `colorcore_export` owns processed still-image writing and original-media H.264 MP4 export.
- `colorcore_memory` owns reusable frame-pool policy and memory-budget accounting.
- `colorcore_threading` owns persistent worker execution, tile generation, and a reusable bounded producer-consumer queue.
- `colorcore_scopes` owns histogram, waveform, RGB parade, reduced-resolution analysis, and threaded histogram accumulation.
- `colorcore_desktop` owns Qt widgets, actions, status display, and image preview.
- `colorcore_media_tests` validates image loading, video metadata errors, timestamp conversion, video playback, proxy generation/selection, end-of-stream handling, seeking, and stale-generation filtering through GoogleTest and CTest.
- `colorcore_processing_tests` validates scalar formula correctness, graph behavior, curves, LUTs, SIMD fallback behavior, and scopes.
- `colorcore_memory_tests` validates frame-pool allocation, reuse, trimming, and safe frame return.
- `colorcore_threading_tests` validates worker execution, future exception propagation, shutdown behavior, and tile coverage.
- `colorcore_export_tests` validates processed image export, image resize, overwrite/invalid-path handling, H.264 output opening, exported frame counts, cancellation cleanup, and original-media export selection.
- `colorcore_diagnostics_tests` validates hardware and dependency-version collection.
- `colorcore_stress_tests` validates repeated processing, repeated video open/close shutdown, and repeated export cancellation cleanup.

## Architecture Diagram

```mermaid
flowchart LR
    UI["Qt Desktop UI"] --> Media["colorcore_media"]
    UI --> Processing["colorcore_processing"]
    UI --> Scopes["colorcore_scopes"]
    UI --> Export["colorcore_export"]
    UI --> Diagnostics["colorcore_diagnostics"]
    Media --> Core["colorcore_core"]
    Processing --> Core
    Processing --> Threading["colorcore_threading"]
    Scopes --> Processing
    Scopes --> Threading
    Export --> Media
    Export --> Processing
    Memory["colorcore_memory"] --> Processing
    Tests["GoogleTest / CTest"] --> Core
    Tests --> Media
    Tests --> Processing
    Tests --> Threading
    Tests --> Memory
    Tests --> Scopes
    Tests --> Export
    Tests --> Diagnostics
```

## Data Flow

### Still Images

1. The Qt main window asks `colorcore_media::ImageLoader` to load a selected path.
2. `ImageLoader` validates the path and extension, decodes with OpenCV, converts supported images to RGBA8, and returns `LoadedImage`.
3. The desktop layer converts the RGBA bytes into a floating-point RGBA frame and preserves that as the original input.
4. Adjustment controls update `ProcessingParameters`.
5. The selected preview backend applies enabled operations. Scalar uses reusable `ProcessingWorkspace` buffers, multithreaded scalar uses the persistent preview worker pool, and SIMD backends use runtime CPU feature checks with scalar fallback.
6. The desktop layer converts the processed frame to RGBA8 for display.
7. The desktop layer copies the processed float frame for background scope analysis.
8. `colorcore_scopes` computes luminance/RGB histograms, waveform, and RGB parade from a reduced-resolution analysis pass.
9. `PreviewWidget` paints the image with `Qt::KeepAspectRatio` sizing for fit-to-window mode or a bounded zoom factor plus clamped drag panning for manual zoom.

### Video

1. The Qt main window asks `colorcore_media::VideoPlaybackSession` to open a selected video path.
2. The media layer opens FFmpeg format and codec contexts through RAII wrappers, finds the best video stream, and reports metadata.
3. A demux thread reads compressed packets into a bounded packet queue.
4. A decode thread consumes packets, decodes frames, converts them to RGBA8 with `libswscale`, and pushes decoded frames into a bounded decoded-frame queue.
5. A processing thread applies the current preview processor and pushes processed frames into a bounded preview queue.
6. The Qt timer drains the newest preview frame, ignores frames from stale seek generations, and presents the copied `QImage`.
7. The newest displayed processed preview frame is coalesced into the background scope worker for reduced-resolution histogram, waveform, and parade analysis.

### Proxy Preview

1. `colorcore_media::recommendProxy` estimates whether a source should use a proxy from resolution, bitrate, codec, and optional measured decode FPS.
2. `ProxyGenerationJob` runs FFmpeg proxy generation on a background `std::jthread`.
3. Proxy output is written to a temporary file and moved into place only after the trailer is finalized.
4. Cancellation or failure removes partial proxy output.
5. `ProxySelection` chooses proxy media for preview when enabled and always returns original media for export source selection.
6. The desktop layer switches playback by reopening `VideoPlaybackSession` against the selected preview path.

### Export

Still-image export starts from the preserved full-resolution original float frame and applies the current `ProcessingGraph` with current parameters. PNG, JPEG, and TIFF exports convert the processed result to RGBA8 before writing through OpenCV. EXR export writes the processed RGB channels as 32-bit floating-point data when the installed OpenCV build provides an OpenEXR writer. The export module validates output paths and overwrite permission before writing.

Video export starts from `colorcore_media::exportSourcePath`, so proxy preview never becomes the final export source. `colorcore_export` opens the original video with FFmpeg, decodes frames, reuses export-scoped RGBA8 and floating-point buffers while converting each frame to the same representation used by previews, applies the processing graph, converts the processed frame to YUV420P, encodes H.264 in MP4, and writes to a temporary output path. The temporary file is renamed into place only after FFmpeg writes the trailer and the completed output reopens successfully.

OpenCV calls, FFmpeg calls, and color-processing formulas do not live inside Qt widgets. Qt-specific code does not decode media files or apply pixel formulas directly.

## Error Propagation

Milestone 1 errors use `colorcore::core::Result<T>` and `colorcore::core::Error`. Errors carry:

- a stable `ErrorCode`,
- a user-facing message,
- optional technical detail such as a path or OpenCV exception text.

The main window displays the message in a dialog, stores the most recent error in the side panel, and logs a structured event.

## Ownership

The media layer returns owned `std::vector<std::uint8_t>` RGBA buffers. Video playback owns bounded compressed-packet, decoded-frame, and processed-preview queues. `VideoFrame` owns decoded RGBA8 bytes and carries a generation identifier for seek invalidation. Proxy metadata records original/proxy paths, dimensions, frame rate, duration, frame count, codec, bitrate, and proxy byte size for the active session.

The processing layer owns `Frame` storage as `std::vector<float>`. `ProcessingWorkspace` keeps two same-size scratch buffers and reuses them across repeated parameter changes. `FramePool` provides a thread-safe reusable frame reservoir for future modules that need shared temporary frame ownership. Scope results own compact histogram arrays and raster intensity buffers.

The desktop layer copies preview bytes into `QImage`, so the preview does not refer to temporary conversion storage.

Qt child widgets are owned by Qt's parent hierarchy. Stored widget pointers in `MainWindow` are non-owning convenience references.

## Thread Responsibilities

The Qt UI thread owns widgets, dialogs, and preview presentation. Still-image preview processing follows the selected backend: scalar preview reuses `ProcessingWorkspace`, multithreaded preview submits tiles to a persistent worker pool, and SIMD preview selects safe CPU-specific code paths with scalar fallback. The processed still-image frame is submitted to a persistent scope worker. During playback, the newest displayed processed video preview frame is also submitted to that worker. The worker keeps only the newest pending request, converts video frames to floating-point scope input off the UI thread, computes the newest scope result, and posts it back to the UI thread by generation identifier so stale results are ignored.

Video sessions own three persistent `std::jthread` workers: demux, decode, and preview processing. Stop and seek close queues, request cancellation, join workers, reset FFmpeg resources, and increment the playback generation before restarting.

Proxy generation owns one background `std::jthread` per active job. The job publishes progress through a mutex-protected snapshot, supports stop-token cancellation, and joins deterministically before destruction.

Video export owns one background `std::jthread` per active job. The job publishes processed-frame count, completion percentage, and export FPS through a mutex-protected snapshot. Cancellation uses `std::stop_token` and removes the temporary output file.

`ThreadPool` owns persistent `std::jthread` workers. Submitted tasks enter a bounded queue, workers drain queued tasks, and `std::future` carries results or exceptions back to the caller. There are no detached threads.

Scope histogram generation has both scalar and threaded entry points. The threaded path uses thread-local histograms and a final reduction instead of per-pixel atomic increments.

## Logging

The application creates a `colorcore::diagnostics::Logger` at startup and passes it to the main window. Log entries are key/value lines written to standard error. Startup logging records Qt, OpenCV, FFmpeg, compiler, operating system, CPU, core count, and SIMD feature availability. No global logger singleton is used.

The process installs a terminate handler that writes a final structured stderr record before aborting if an exception escapes normal handling.

## Application Shutdown

Main-window shutdown stops Qt timers, stops and destroys the active video playback session, cancels and joins proxy/export jobs, clears pending scope requests, requests scope-worker cancellation, joins the scope thread, and requests thread-pool shutdown. Media and export FFmpeg resources are held in RAII wrappers and release as their owning objects leave scope.

## Excluded

Proxy metadata is session-local until project-file support exists. Export is video-only for video sources; source audio tracks are not muxed into exported MP4 files.
