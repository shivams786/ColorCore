# ColorCore Threading Model

This document reflects the implementation through Milestone 12.

## Current Threads

The Qt UI thread owns widgets, user interaction, image-open dialogs, and preview presentation.

`colorcore::threading::ThreadPool` owns persistent `std::jthread` workers. Workers are created once when the pool is constructed and reused for submitted tasks. No worker is created per tile or per frame.

The desktop window also owns one persistent scope coordinator thread. It waits for still-image or video-preview scope requests, keeps only the newest pending request, converts video preview frames to the floating-point analysis representation off the UI thread, computes scopes off the UI thread, and posts results back to Qt through queued invocation.

Each `colorcore::media::VideoPlaybackSession` owns three persistent `std::jthread` workers:

- demux thread: reads compressed packets through `libavformat`;
- decode thread: decodes packets through `libavcodec` and converts frames with `libswscale`;
- processing thread: applies the current preview processor and fills the UI preview queue.

The Qt UI thread never calls FFmpeg decode functions directly. It opens a playback session, controls play/pause/seek, and drains processed preview frames on a Qt timer.

Each active `colorcore::media::ProxyGenerationJob` owns one background `std::jthread`. That thread decodes the original video, scales frames with `libswscale`, encodes an MPEG-4 MP4 proxy, and publishes progress snapshots for the UI to poll. The UI thread starts, cancels, and observes the job; it does not generate proxy frames directly.

Each active `colorcore::exporting::VideoExportJob` owns one background `std::jthread`. That thread decodes the original video, applies the CPU processing graph frame by frame, encodes H.264 MP4 output, and publishes progress snapshots for the UI to poll. The UI thread starts, cancels, and observes the job; it does not decode or encode export frames.

## Task Queue

The thread pool uses a bounded queue of `std::packaged_task<void()>` work items. `submit()` blocks when the queue is full and rejects new work after `requestStop()`.

Task results and exceptions are propagated through `std::future`.

Video playback uses `colorcore::threading::BoundedQueue` for compressed packets, decoded frames, and processed preview frames. Initial capacities are:

- packet queue: 32 packets;
- decoded frame queue: 6 frames;
- preview queue: 3 frames.

The queues support blocking push/pop, close, move-only values, and `std::stop_token` cancellation.

## Shutdown

Thread-pool shutdown follows this order:

1. Stop accepting new work.
2. Request stop on each `std::jthread`.
3. Wake blocked producers and workers.
4. Let existing queued tasks drain.
5. Join workers through `std::jthread` destruction.

There are no detached threads.

Video session shutdown follows the same cancellation shape:

1. Mark the session as not running and unpause blocked workers.
2. Close packet, decoded-frame, and preview queues.
3. Request stop on demux, decode, and processing workers.
4. Join workers.
5. Release the FFmpeg decoder context and queued frame storage.

Seeking performs this shutdown, increments a generation identifier, reopens FFmpeg state at the requested timestamp, and restarts the worker set. The UI ignores frames whose generation does not match the current session generation.

Proxy job shutdown requests stop, lets FFmpeg cleanup run through RAII wrappers, joins the worker, and removes the temporary output file when cancellation or failure occurs.

Video export job shutdown follows the same shape: request stop, allow FFmpeg RAII wrappers to close codec/format resources, join the worker, and remove the temporary output file on cancellation or failure. The final output path is only replaced after the temporary file is finalized and reopened successfully.

## Tiled Processing

`generateTiles()` splits a 2D grid into non-overlapping tiles and produces smaller edge tiles where dimensions are not divisible by tile size.

`processFrameMultithreaded()` submits one task per tile. Each task reads only its source tile and writes only its destination tile, so local operations have no overlapping writes.

The threaded backend applies the same scalar formulas and operation order as the scalar graph:

1. Exposure
2. Contrast
3. Curves
4. Saturation
5. LUT
6. Gamma
7. Grayscale

The threaded backend is tested against the scalar graph for numerical agreement.

## Scopes

Scope histogram generation has scalar and threaded implementations. The threaded implementation splits sampled rows across workers, accumulates one histogram per task, and merges the results after the futures complete. This avoids a shared atomic increment for every pixel.

Waveform and RGB parade generation are scalar in Milestone 8, but they run on the background scope worker using a reduced-resolution analysis pass for both still-image and video preview samples, so they do not block the UI thread.

## Cancellation

The threaded processor accepts a `std::stop_token`. Tile tasks check the token between rows and report `ProcessingCancelledError` if cancellation is requested.

The UI does not yet run full still-image preview processing asynchronously. Scope jobs use generation identifiers to discard outdated scope results safely.
Video playback uses generation identifiers to discard stale frames after seeks. Queue close and stop-token paths wake blocked producers and consumers during shutdown.
Proxy generation checks its stop token while reading and processing frames. Cancellation reports `ProcessingCancelledError` and does not leave a completed proxy path behind.
Video export checks its stop token before opening work and between decoded frames. Cancellation reports `ProcessingCancelledError`, closes FFmpeg state, and removes temporary output.

## Future Work

Final hardening should add long-running export stress tests and sanitizer runs on a toolchain with the required runtimes.
