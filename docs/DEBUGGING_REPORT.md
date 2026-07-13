# ColorCore Debugging Report

This report is intentionally evidence-based.

## Current Status

The project configures, builds, and passes the current CTest suite in the MSYS2 UCRT64 environment used for Milestone 12. No known critical runtime defect is open from the automated tests.

## Reporting Rule

For each real bug, record:

- symptom,
- root cause,
- investigation method,
- debugging tool,
- fix,
- regression test.

Do not add speculative bugs or invented debugging stories.

## Recorded Bugs

### Missing stop-token include in public video header

- Symptom: `VideoPlaybackSession.hpp` failed to compile in multiple translation units with `std::stop_token has not been declared`.
- Root cause: the public header declared private methods using `std::stop_token` but did not include `<stop_token>`.
- Investigation method: first Milestone 9 build with strong compiler warnings enabled.
- Debugging tool: CMake/Ninja compiler output.
- Fix: added `<stop_token>` to `include/colorcore/media/VideoPlaybackSession.hpp`.
- Regression test: full CMake build and CTest suite.

### FFmpeg stream lookup const mismatch

- Symptom: `av_find_best_stream` rejected a `const AVFormatContext*`.
- Root cause: the helper accepted `const AVFormatContext&`, but the FFmpeg API requires a mutable `AVFormatContext*`.
- Investigation method: compiler diagnostics from `src/media/VideoPlaybackSession.cpp`.
- Debugging tool: CMake/Ninja compiler output.
- Fix: changed the helper to accept `AVFormatContext&`.
- Regression test: `colorcore_media_tests` builds and exercises video metadata/playback.

### Deprecated packet initialization in video tests

- Symptom: the test media generator emitted an `av_init_packet` deprecation warning.
- Root cause: the test used an older FFmpeg packet initialization API.
- Investigation method: compiler warning review during the first Milestone 9 build.
- Debugging tool: CMake/Ninja warning output.
- Fix: replaced `av_init_packet` with value-initialized `AVPacket`.
- Regression test: warning-free rebuild of the media test target.

### Raw-video fixture used unsupported containers

- Symptom: video playback tests produced end-of-stream without decoded frames, and FFmpeg reported raw RGB/BGR was unreadable in AVI or rejected by Matroska.
- Root cause: the self-generated test video used containers that did not support the raw RGB stream in this FFmpeg build without special options.
- Investigation method: CTest failure output and FFmpeg muxer diagnostics.
- Debugging tool: CTest `--output-on-failure`.
- Fix: switched the generated fixture to the NUT container for raw test frames.
- Regression test: `VideoPlaybackSessionTests.DecodesTinyVideoSignalsEndOfStreamAndShutsDown` and `VideoPlaybackSessionTests.RepeatedSeekInvalidatesStaleFrames`.

### Curve editor narrowing warnings

- Symptom: `CurveEditorWidget.cpp` emitted `-Wfloat-conversion` warnings for guide-line drawing.
- Root cause: `QPainter::drawLine` selected an integer overload when passed `QRectF` coordinate values.
- Investigation method: warning review from the first full build.
- Debugging tool: CMake/Ninja warning output.
- Fix: changed guide-line drawing to use `QPointF` overloads.
- Regression test: final full build with strong warnings enabled.

### Proxy output-context detail string compile failure

- Symptom: `ProxyManager.cpp` failed to compile at the FFmpeg output-context error detail expression.
- Root cause: a ternary expression used `{}` as the string fallback, which was ambiguous in that context.
- Investigation method: first Milestone 10 build with strong compiler warnings enabled.
- Debugging tool: CMake/Ninja compiler output.
- Fix: replaced the fallback with `std::string {}` and removed an unused helper detected in the same build.
- Regression test: full CMake build and CTest suite.

### Direct libavutil include failed in C++ mode

- Symptom: `src/diagnostics/HardwareInfo.cpp` failed to compile with `#error missing -D__STDC_CONSTANT_MACROS / #define __STDC_CONSTANT_MACROS`.
- Root cause: the diagnostics module included `libavutil/avutil.h` directly in a C++ translation unit, and this FFmpeg build expects `__STDC_CONSTANT_MACROS` to be defined first.
- Investigation method: first Milestone 12 debug build after adding dependency-version diagnostics.
- Debugging tool: CMake/Ninja compiler output.
- Fix: defined `__STDC_CONSTANT_MACROS` before the FFmpeg include boundary in `HardwareInfo.cpp`.
- Regression test: full debug build and CTest suite.

### Sanitizer builds failed late when runtimes were missing

- Symptom: ASan, UBSan, and TSan configurations compiled many objects and then failed at executable link with missing `-lasan`, `-lubsan`, or `-ltsan`.
- Root cause: the CMake sanitizer option applied `-fsanitize=...` flags without first checking whether the selected MSYS2 UCRT64 toolchain could link the corresponding sanitizer runtime.
- Investigation method: Milestone 12 sanitizer build attempts.
- Debugging tool: CMake/Ninja linker output and follow-up sanitizer configure checks.
- Fix: added `colorcore_validate_sanitizers()` to perform a compile-and-link probe during CMake configuration and fail fast with a clear message when the runtime is unavailable.
- Regression test: normal debug configure/build/CTest still pass; ASan/UBSan/TSan validation builds now fail during configure with explicit missing-runtime messages.

## Pending Verification

Future manual UI, long-playback, long-export, and hardening work should add new entries only for confirmed defects.
