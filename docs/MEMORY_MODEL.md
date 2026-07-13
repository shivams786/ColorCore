# ColorCore Memory Model

This document reflects the implementation through Milestone 12.

## Frame Ownership

`colorcore::processing::Frame` owns a contiguous `std::vector<float>` containing RGBA32F pixels. Each frame records its dimensions and row stride in float elements. `FrameView` and `MutableFrameView` provide non-owning access for scalar operations.

Loaded media keeps the original decoded RGBA8 bytes only long enough to create:

- a copied Qt preview image,
- a floating-point original frame used as the immutable still-image processing source.

## Processing Buffer Reuse

`ProcessingWorkspace` owns two reusable `Frame` buffers. `ProcessingGraph` uses these buffers as ping-pong targets for enabled scalar operations. When the user moves adjustment sliders repeatedly on the same image dimensions, those buffers are reused instead of allocating full-size scratch frames on every refresh.

The main window reports approximate memory for:

- the preserved original floating-point frame,
- reusable processing workspace buffers.

Milestone 8 scope analysis copies the current processed preview frame once before handing it to the background scope worker. This keeps worker access independent from the reusable processing workspace. Scope outputs are bounded by the selected histogram bin count and fixed waveform/parade raster sizes.

## Video Queue Memory

Video playback uses bounded queues so decoded media cannot grow without limit:

- compressed packet queue: 32 packets by default;
- decoded frame queue: 6 RGBA8 frames by default;
- processed preview queue: 3 RGBA8 frames by default.

`VideoFrame` owns its RGBA8 bytes in a `std::vector<std::uint8_t>`. FFmpeg format, codec, frame, packet, and scaler resources are wrapped in RAII owners and released when a session is stopped, seeked, or destroyed. Seek restarts the worker pipeline with a new generation identifier so stale queued frames are discarded by the UI.

## Proxy Storage

Proxy generation writes to a temporary sibling path first and renames it to the configured proxy path only after FFmpeg successfully writes the trailer. Cancellation and errors remove the temporary file. Proxy metadata for the active session tracks original/proxy paths, source and proxy dimensions, duration, frame rate, generated-frame count, codec, bitrate, and proxy byte size.

The default proxy directory is `.colorcore-proxies` next to the original media, and proxy filenames include the requested 360p, 540p, or 720p target label.

## Export Storage

Still-image export processes the preserved original float frame into a short-lived export workspace and writes the completed image through OpenCV. The desktop preview workspace is not reused for export, so changing export output does not invalidate the live preview buffers.

Video export writes to a temporary sibling path first and renames it to the requested output only after FFmpeg successfully writes the trailer and the completed output reopens for validation. Cancellation and errors remove the temporary file.

The video export path decodes and processes one frame at a time and does not retain an unbounded frame queue. It keeps reusable buffers for decoded RGBA8 source bytes, the converted floating-point source frame, the processed RGBA8 output bytes, and the processing graph workspace for the duration of the export job.

## Frame Pool

`colorcore::memory::FramePool` is a thread-safe reusable frame reservoir with an explicit byte budget.

`FramePool::acquire()` returns a `std::shared_ptr<Frame>` with a custom deleter. When the last owner releases the frame, it returns to the pool's available list. The deleter captures shared internal state, so returning a leased frame remains safe even if the `FramePool` wrapper object has already been destroyed.

The pool tracks approximate allocated bytes for both leased and available frames. `trim()` releases frames that are currently available and reduces the tracked allocation count.

## Current Limits

The video pipeline has bounded queues, but it does not yet reuse decoded preview frame buffers through the frame pool. Preview video processing currently allocates conversion buffers per processed frame. Proxy metadata is session-local because persistent project files are not implemented yet. The project does not yet include LRU caches.

## Future Work

Later milestones will add:

- decoded video frame-pool reuse,
- cache eviction policy,
- memory pressure reporting,
- sanitizer-backed leak checks once the local toolchain supports them.
