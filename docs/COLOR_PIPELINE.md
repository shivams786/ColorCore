# ColorCore Color Pipeline

This document reflects the still-image, preview-video, and export processing pipeline through Milestone 12.

## Working Representation

Loaded PNG, JPEG, BMP, and TIFF images are decoded by OpenCV into RGBA8 bytes, then converted to an internal floating-point RGBA frame. Decoded original or proxy video frames are converted by FFmpeg/`libswscale` into RGBA8 bytes and use the same floating-point preview processing path.

Channel values are normalized to `0.0` through `1.0`, but scalar operations may temporarily produce values outside that range.

Alpha is preserved by all Milestone 2 operations.

## Operation Order

The scalar, tiled scalar, and SIMD backend paths apply enabled operations in this order:

1. Exposure
2. Contrast
3. Curves
4. Saturation
5. LUT
6. Gamma
7. Grayscale

The graph skips identity operations, so default parameters copy the original frame unchanged.

## Formulas

Exposure:

```text
output = input * 2^exposureStops
```

Contrast:

```text
output = (input - pivot) * contrast + pivot
```

Saturation uses Rec. 709 luminance coefficients:

```text
luminance = R * 0.2126 + G * 0.7152 + B * 0.0722
output = luminance + saturation * (input - luminance)
```

Gamma:

```text
output = input^(1 / gamma)
```

Zero and negative values pass through unchanged to avoid invalid floating-point results. Gamma parameters must be positive.

Grayscale:

```text
luminance = R * 0.2126 + G * 0.7152 + B * 0.0722
R = luminance
G = luminance
B = luminance
```

## Clamping

Intermediate scalar operations do not clamp after each operation. Clamping happens only when converting the processed floating-point frame back to RGBA8 for the Qt preview.

## Precision

The current pipeline uses 32-bit floating-point channel storage. The scalar implementation is the correctness reference for threaded and SIMD backends.

## Backends

Available backend identifiers are:

- `Scalar`
- `MultithreadedScalar`
- `SSE41`
- `AVX2`
- `Automatic`

`Automatic` selects AVX2 when available, then SSE4.1, then scalar. Explicit unsupported SIMD requests also fall back to scalar to avoid executing unsupported instructions.

SIMD source files are compiled separately with the necessary compiler flags. Runtime CPU feature checks happen before calling those functions.

## Curves

ColorCore currently stores master, red, green, and blue curves as ordered control points. Evaluation uses monotone cubic Hermite interpolation with overshoot limiting and clamps the final evaluated value to `0.0` through `1.0`.

Curve application order is:

```text
master channel value -> per-channel curve
```

The curve model can generate lookup tables of arbitrary size. The live preview path currently evaluates curves directly; cached LUT application can be added as a later optimization.

## LUTs

ColorCore supports `.cube` 1D and 3D LUT parsing with:

- comments,
- blank lines,
- `TITLE`,
- `DOMAIN_MIN`,
- `DOMAIN_MAX`,
- `LUT_1D_SIZE`,
- `LUT_3D_SIZE`,
- floating-point entries.

1D LUTs use linear interpolation. 3D LUTs use trilinear interpolation. LUT strength blends between the input color and LUT output:

```text
output = input + strength * (lut(input) - input)
```

## Scopes

Scopes are analysis outputs, not grading operations. After the current still-image preview frame is processed, the desktop layer sends a copied floating-point frame to the background scope worker. During video playback, the newest displayed processed preview frame is queued to the same worker and converted to the floating-point representation off the UI thread.

The scopes module computes:

- luminance histogram,
- red, green, and blue histograms,
- luminance waveform,
- RGB parade.

Histogram bin counts are 256, 512, or 1024. Analysis can be downsampled to 640 x 360, 320 x 180, or 160 x 90 before accumulation. Waveform and parade rasters support linear or logarithmic intensity scaling.

## Proxy Preview

Proxy media is a decode source for preview only. When proxy preview is enabled, the same preview processing graph is applied to frames decoded from the proxy file. Export source selection remains pinned to the original media path in the media layer.

## Export

Still-image export starts from the preserved original full-resolution float frame and applies the current processing graph. PNG, JPEG, and TIFF exports convert the result to RGBA8 before writing. EXR export writes the processed RGB channels as 32-bit floating-point BGR data through OpenCV. JPEG quality is configurable from the UI and API; PNG uses the same quality slider as an inverse compression hint.

Video export starts from the original media path, not the proxy preview path. Each decoded source frame is converted to RGBA8, copied into a reusable float-frame representation, processed through the same graph and operation order as preview, copied into a reusable RGBA8 output buffer, then converted to YUV420P for H.264 MP4 encoding.

The export path supports source resolution, 720p, 540p, and 360p UI selections, plus source, 24, 30, and 60 FPS frame-rate selections. The API also accepts explicit output dimensions and frame-rate rationals. H.264/YUV420P output requires even dimensions, so odd dimensions are normalized to even values.

## Not Implemented Yet

Sharpening, blur, temperature/tint, highlights/shadows, lift/gamma/gain/offset, audio muxing during video export, and arbitrary export presets are not implemented yet. Video playback currently applies the processing graph but is not yet optimized with reusable video frame-pool buffers.
