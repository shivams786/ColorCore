ColorCore Development Milestones

Complete these milestones sequentially.

A milestone is complete only when:

the project builds,
relevant tests pass,
acceptance criteria are satisfied,
errors are handled,
documentation is updated,
no known critical defect remains.
Milestone 1 — Application Foundation
Goal

Create a clean, tested desktop application foundation.

Implement
C++20 CMake project
Qt 6 Widgets application
main application window
image preview widget
PNG and JPEG loading through OpenCV
aspect-ratio-preserving display
fit-to-window behavior
basic zoom support
file-open action
recent error display
structured logging
compiler warnings
GoogleTest integration
CTest integration
basic README build instructions
Architecture

Create separate modules for:

application entry point,
UI,
media loading,
core error handling.

Do not put OpenCV loading logic directly inside the main window.

Tests

Add tests for:

successful image loading,
unsupported or missing file handling,
dimension extraction,
empty image rejection.
Acceptance criteria
CMake configuration succeeds.
The project compiles.
The application opens without crashing.
PNG and JPEG files load successfully.
Images preserve aspect ratio while resizing.
Invalid files show a useful error.
Tests run through CTest.
Processing logic is not embedded in Qt widgets.
Excluded

Do not implement:

FFmpeg,
video playback,
color grading,
multithreading,
SIMD,
curves,
LUTs,
scopes,
proxies,
export.
Milestone 2 — Scalar Color-Processing Pipeline
Goal

Create the correct CPU reference implementation.

Implement
floating-point internal frame representation
frame views
exposure
contrast
saturation
gamma
grayscale
processing parameter model
modular processing operation interface
processing graph
enable and disable operations
reset individual control
reset all controls
before-and-after comparison
Qt adjustment sliders
debounced preview refresh
Processing rules
Use floating-point intermediate values.
Do not clamp after every operation.
Keep processing code outside Qt widgets.
Preserve the original input frame.
Treat scalar processing as the correctness reference.
Tests

Add unit tests for:

exposure formula
contrast pivot
saturation
gamma
grayscale
identity parameters
invalid parameter handling
deterministic repeated processing
Acceptance criteria
Controls update the preview correctly.
Original and processed frames can be compared.
Identity settings preserve the original within tolerance.
Processing logic is modular.
The UI remains usable with normal 1080p images.
Unit tests validate all operations.
Milestone 3 — Frame Pool and Memory Model
Goal

Reduce unnecessary allocation and establish explicit memory ownership.

Implement
reusable Frame class
immutable frame view
mutable frame view
thread-safe frame pool
configurable memory budget
approximate allocated-byte tracking
available-frame tracking
safe return of frames to the pool
processing output buffer reuse
memory diagnostics panel
docs/MEMORY_MODEL.md
Tests

Add tests for:

frame allocation
frame reuse
different dimensions
different pixel formats
pool memory limit
trim behavior
safe destruction
repeated acquisition and release
Acceptance criteria
Repeated slider changes reuse buffers.
Large frame allocation is not performed unnecessarily.
Memory metrics are visible.
Pool memory remains bounded.
No leaks are reported by AddressSanitizer.
Milestone 4 — Thread Pool and Tiled Processing
Goal

Add safe persistent multithreading.

Implement
persistent thread pool
bounded task queue
std::jthread workers
std::stop_token cancellation
exception propagation
queued-task metrics
active-task metrics
tile generator
multithreaded scalar backend
configurable worker count
configurable tile size
cancellation of outdated preview requests
docs/THREADING_MODEL.md
Tiling

Support tile sizes such as:

64 × 64
128 × 64
128 × 128

Handle:

edge tiles
image stride
non-overlapping writes
deterministic output
Tests

Add tests for:

task submission
task exceptions
clean shutdown
cancellation
blocked queue shutdown
multiple producers
multiple consumers
tile coverage
no overlapping tile writes
scalar versus threaded output
Acceptance criteria
Worker threads persist across frames.
No new thread is created per tile or frame.
Scalar and multithreaded results match.
ThreadSanitizer reports no known data races.
Application shutdown is clean.
Outdated preview jobs can be cancelled.
Milestone 5 — SIMD Processing Backend
Goal

Implement safe CPU vectorization with runtime fallback.

Implement
CPU feature detection
scalar backend
SSE4.1 backend
AVX2 backend
automatic backend selection
SIMD exposure
SIMD contrast
SIMD saturation
SIMD grayscale
unaligned memory support
tail processing
stride-aware processing
backend selection UI
benchmark harness
Tests

Compare SIMD output against scalar output using:

maximum absolute error
mean absolute error
RMSE
PSNR

Test:

aligned widths
odd widths
tiny images
padded strides
unsupported CPU fallback
NaN and infinity handling where applicable
Acceptance criteria
The application runs without AVX2.
Unsupported instructions are never executed.
Optimized output matches scalar output within documented tolerance.
Benchmark results are saved.
No performance claim is made without measurement.
Milestone 6 — Curves
Goal

Add professional RGB curve adjustments.

Implement
master RGB curve
red curve
green curve
blue curve
curve control points
point insertion
point deletion
point dragging
ordered x-coordinates
smooth interpolation
lookup-table generation
256-entry preview table
higher-precision export table
reset curve
undo and redo
Recommended interpolation

Use one of:

monotonic cubic interpolation
cubic Hermite interpolation
controlled Catmull–Rom interpolation

Avoid visible overshoot.

Tests

Add tests for:

identity curve
endpoint behavior
ordered points
duplicate x-coordinate rejection
interpolation smoothness
LUT generation
per-channel correctness
undo and redo
Acceptance criteria
Identity curves preserve the image.
Curve points remain valid.
Curve editing is responsive.
LUT generation is deterministic.
Undo and redo work correctly.
Milestone 7 — .cube LUT Support
Goal

Load and apply professional LUT files.

Implement
.cube parser
comments
blank lines
TITLE
DOMAIN_MIN
DOMAIN_MAX
LUT_1D_SIZE
LUT_3D_SIZE
floating-point entries
1D LUT
3D LUT
trilinear interpolation
LUT strength
enable and disable
LUT information panel
clear parse errors
Tests

Add tests for:

identity 1D LUT
identity 3D LUT
inverted LUT
grayscale LUT
malformed directive
incomplete data
too many entries
too few entries
invalid dimensions
non-default domains
interpolation edge cases
Acceptance criteria
Valid LUT files load.
Invalid LUT files fail safely.
Identity LUTs preserve the image.
LUT strength works.
LUT processing matches reference samples.
Milestone 8 — Histograms and Scopes
Goal

Add CPU-efficient image-analysis tools.

Implement
luminance histogram
RGB histogram
256, 512, and 1024 bins
linear display
logarithmic display
thread-local accumulation
final histogram reduction
waveform monitor
RGB parade
reduced-resolution analysis
selectable refresh frequency
background scope processing
scope timing metrics
Low-hardware behavior

Provide scope update modes:

every frame
every second frame
every fourth frame
10 FPS
5 FPS

Allow analysis resolution to be reduced independently from preview resolution.

Tests

Add tests for:

total histogram sample count
known solid colors
grayscale ramp
RGB channel separation
scalar versus threaded histogram
waveform bounds
RGB parade channel placement
cancellation
Acceptance criteria
Scope generation does not block the UI.
Histograms are numerically correct.
Scopes remain usable on basic hardware.
Scope memory use remains bounded.
Timing metrics are visible.
Milestone 9 — FFmpeg Video Decoding
Goal

Add safe, bounded, timestamp-aware video playback.

Implement
FFmpeg initialization
media information extraction
libavformat demuxing
libavcodec decoding
libswscale pixel conversion
FFmpeg RAII wrappers
compressed packet queue
decoded frame queue
demux thread
decode thread
processing scheduler
processed preview queue
play
pause
stop
seek
frame stepping
loop playback
dropped-frame count
decode timing
queue depth metrics
generation identifier for seek invalidation
Queue guidance

Initial configurable capacities:

packet queue: 32
decoded frame queue: 6
processed frame queue: 3
Tests

Add tests for:

time-base conversion
queue closure
cancellation
corrupted media
missing video stream
repeated seek
stale-frame invalidation
shutdown during decoding
end-of-stream handling
Acceptance criteria
The UI never decodes video directly.
Queue capacities remain bounded.
Rapid seeking does not show stale frames.
Video can be played and paused.
Shutdown is clean.
FFmpeg resources are released safely.
Milestone 10 — Proxy Workflow
Goal

Enable smooth editing of demanding media on ordinary laptops.

Implement
proxy recommendation logic
360p proxy generation
540p proxy generation
720p proxy generation
background proxy job
progress reporting
cancellation
proxy metadata
original/proxy switching
delete proxy
relink proxy
proxy storage configuration
measured decode-speed comparison
Rules
Proxy media is for preview only.
Final export must use original media.
Proxy generation must not block the UI.
Temporary files must be cleaned after cancellation or failure.
Tests

Add tests for:

proxy metadata
cancellation
partial-file cleanup
proxy relinking
original/proxy selection
export source selection
repeated proxy generation
Acceptance criteria
High-resolution video can use a lower-resolution preview.
The user can switch between proxy and original media.
Export never accidentally uses proxy media.
Proxy jobs can be cancelled safely.
Milestone 11 — Image and Video Export
Goal

Export fully processed media.

Image export

Implement:

PNG
JPEG
TIFF
optional EXR
quality setting
output resize
overwrite confirmation
full-resolution processing
Video export

Implement:

H.264 MP4
CRF setting
bitrate setting
original resolution
custom resolution
source frame rate
custom frame rate
progress
processed frame count
export FPS
cancellation
temporary-file cleanup
output validation
Export pipeline
Original media
    ↓
Decode
    ↓
Full-resolution CPU processing
    ↓
Encode
    ↓
Mux
    ↓
Output file
Tests

Add tests for:

image export dimensions
image export processing
video export opening
expected frame count
cancellation
temporary-file cleanup
invalid output path
overwrite handling
original media selection
Acceptance criteria
Exported files contain the grading result.
Draft preview buffers are not used for final export.
Proxy media is not used for final export.
Cancellation is safe.
Output files can be opened by standard media tools.
Milestone 12 — Profiling, Hardening, and Portfolio Release
Goal

Turn the project into a polished, evidence-based portfolio project.

Implement
AddressSanitizer build
UndefinedBehaviorSanitizer build
ThreadSanitizer build where supported
clang-tidy integration
clang-format configuration
repeatable benchmark suite
performance result export
stress tests
hardware diagnostics
polished logging
crash-safe error reporting
architecture diagrams
technical demo
final README
Benchmark inputs

Use fixed test media:

1280 × 720 image
1920 × 1080 image
3840 × 2160 image
1080p video
optional 4K video
Benchmark operations

Measure:

exposure
contrast
saturation
full grading pipeline
curves
LUT
histogram
waveform
blur
sharpen
Compare
scalar
multithreaded scalar
SSE4.1
AVX2
different worker counts
different tile sizes
draft preview
balanced preview
full preview
Report

Record:

average time
minimum time
maximum time
standard deviation
95th percentile
frames per second
speedup
memory usage
CPU model
compiler
compiler flags
worker count
tile size
Documentation

Complete:

README.md
docs/ARCHITECTURE.md
docs/COLOR_PIPELINE.md
docs/THREADING_MODEL.md
docs/MEMORY_MODEL.md
docs/PERFORMANCE_REPORT.md
docs/DEBUGGING_REPORT.md
docs/TEST_STRATEGY.md
Debugging report

Document at least five genuine bugs.

For each bug include:

symptom
root cause
investigation method
debugging tool
fix
regression test
Acceptance criteria
All supported tests pass.
No known critical leak remains.
No known critical data race remains.
Build instructions are reproducible.
Benchmark instructions are reproducible.
Performance claims use actual measurements.
Demo media and screenshots are included.
Known limitations are stated honestly.
Definition of Project Completion

ColorCore is considered complete when:

all milestones are implemented,
tests pass,
media processing is stable,
memory remains bounded,
video playback works through bounded queues,
proxy playback works,
export uses original media,
scalar, threaded, and SIMD backends are validated,
benchmarks are published,
architecture and debugging reports are complete,
the project runs on an ordinary laptop without dedicated graphics hardware.