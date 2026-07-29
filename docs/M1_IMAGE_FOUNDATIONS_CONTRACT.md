# M1 Image Foundations Contract

## 1. Status and scope

This document freezes the design and test contract for the M1 image-foundation work identified by
`M1-002` through `M1-005`. It is based on the M0 checkpoint
`19cb05625059d25d66cedc210f8b789cb27e4bdc` and the frozen compatibility checkpoint
`883a1cd4d292fb55032167d28ea20b24db30607a`.

This contract does not itself change production behavior. The next implementation slice is limited
to internal checked image normalization, bounded call-local workspace, and their unit tests. Public
C ABI integration, plugin capability routing, trace, CLI, Worker, and MCP changes require later,
separately reviewed slices.

The controlling constraints remain:

- C11 public ABI, C++17 header-only wrapper, and C++20 internals;
- no STL, exceptions, third-party types, or allocator objects across the C or plugin ABI;
- no image-file decoder, network access in native code, new production dependency, or barcode
  algorithm;
- no weakening or replacement of the frozen M0 compatibility tests.

## 2. Compatibility anchors

- `AIBC_ABI_VERSION` remains `0x00010000` throughout M1.
- Product version remains 0.1.0 until every M1 gate passes; only the complete M1 release may become
  0.2.0.
- Every existing M0 structure field, offset, type width, minimum-size constant, function signature,
  calling convention, and export remains unchanged.
- `AIBC_V1_SCAN_OPTIONS_MIN_SIZE` remains 16, ending at `timeout_ms`.
- The plugin ABI table is not extended. The plugin continues to export only `aibc_plugin_query`.
- M0-sized or null ScanOptions mean full stored image, trace none, and existing result limits.
- M0 clients and orientation-0 M0 plugins remain executable compatibility gates in every supported
  native matrix.

## 3. Frozen future C ABI target

The following declarations describe the target for the later public-ABI integration slice. They
are not added to the public header by the contract-only slice.

### 3.1 Orientation constants

`orientation_degrees` keeps its existing `uint32_t` representation and offset. New source-level
constants will define exactly these values:

| Constant | Value | Meaning |
|---|---:|---|
| `AIBC_ORIENTATION_0` | 0 | Stored image is already upright. |
| `AIBC_ORIENTATION_90` | 90 | Rotate stored coordinates clockwise 90 degrees to present upright. |
| `AIBC_ORIENTATION_180` | 180 | Rotate stored coordinates clockwise 180 degrees to present upright. |
| `AIBC_ORIENTATION_270` | 270 | Rotate stored coordinates clockwise 270 degrees to present upright. |

No other orientation value is valid.

### 3.2 Region

The future `aibc_v1_region` uses only fixed-width fields:

```c
typedef struct aibc_v1_region {
    uint32_t struct_size;
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} aibc_v1_region;
```

`AIBC_V1_REGION_MIN_SIZE` is 24. The expected current layout is alignment 4, size 24, with offsets
0, 4, 8, 12, 16, and 20. MSVC, MinGW, and Linux manifests must nevertheless record and validate
their facts independently rather than pass by comparing platforms to each other.

### 3.3 ScanOptions extension

`aibc_v1_trace_level` has a fixed `uint32_t` representation. Its frozen values are none = 0 and
basic = 1, but basic-trace behavior remains outside the next internal implementation slice.

The future ABI appends these fields after the frozen M0 prefix:

```c
typedef struct aibc_v1_scan_options {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t max_results;
    uint32_t timeout_ms;
    aibc_v1_trace_level trace_level;
    uint32_t reserved0;
    aibc_v1_region region;
} aibc_v1_scan_options;
```

The frozen target offsets are:

| Field | Offset | Size |
|---|---:|---:|
| `struct_size` | 0 | 4 |
| `flags` | 4 | 4 |
| `max_results` | 8 | 4 |
| `timeout_ms` | 12 | 4 |
| `trace_level` | 16 | 4 |
| `reserved0` | 20 | 4 |
| `region` | 24 | 24 |

The expected current size is 48 with alignment 4. `region` is the terminal ABI-v1 field. No later
field may be appended after this inline extensible structure without a separately reviewed ABI
design. The trace slot is frozen now so the region offset cannot move; `AIBC_TRACE_BASIC` behavior
is not part of the next internal implementation slice.

### 3.4 Capability flag

The later integration slice reserves bit 0 as
`AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA`. The same bit is reported in public capability flags
and plugin capability flags. Unknown capability bits remain invalid. M0 plugins report zero.

## 4. Structure-size parsing rules

All field reads use one checked `field_present(struct_size, offset, field_size)` helper. A field is
present only when the complete field lies inside the caller-provided outer structure. Partial fields
are not read and use their default value.

ScanOptions parsing follows this order:

1. Null options are valid defaults.
2. Non-null options smaller than `AIBC_V1_SCAN_OPTIONS_MIN_SIZE` are invalid.
3. The M0 prefix is validated exactly as before.
4. An absent `trace_level` defaults to none. An absent `reserved0` defaults to zero; when present it
   must be zero.
5. The region is absent when its `struct_size` field is not fully present in the outer structure or
   when that field is zero.
6. A present region must have `region.struct_size >= AIBC_V1_REGION_MIN_SIZE`.
7. Checked addition must prove that the outer `options.struct_size` covers
   `offsetof(aibc_v1_scan_options, region) + region.struct_size`. A claimed nested size that exceeds
   the outer size is invalid.
8. The host reads only the known region prefix and ignores a well-formed unknown tail.

These rules allow an M0 caller, a zero-initialized M1 caller, and a future larger caller without
reading beyond any supplied object.

## 5. Stored Gray8 plane contract

- `ImageView.width` and `height` describe stored, pre-orientation coordinates.
- M1 continues to support exactly one Gray8 plane.
- Width and height are non-zero and at most 16,384 each.
- `row_stride >= width`; row padding is permitted.
- `data` is non-null and `data_size <= 64 MiB`.
- The minimum accessible span is calculated with checked `size_t` arithmetic as
  `(height - 1) * row_stride + width`.
- Arithmetic overflow or a computed span above 64 MiB returns `LIMIT_EXCEEDED`; a supplied buffer
  shorter than the computed span returns `INVALID_ARGUMENT`.
- The Gray8 fixture format remains unchanged and may continue requiring an exact `stride * height`
  payload. This stricter file-fixture rule does not redefine the native ImageView span contract.

## 6. ROI and normalization contract

An absent region selects the complete stored image. A present region uses half-open stored-image
coordinates `[x, x + width) x [y, y + height)` and must satisfy all of the following:

- width and height are non-zero;
- flags are zero;
- checked additions for `x + width` and `y + height` do not overflow;
- `x < image.width`, `y < image.height`, and both half-open ends are within the stored image.

Validation and normalization occur before plugin routing. For a valid region:

1. Compute `offset = y * row_stride + x` with checked arithmetic.
2. Compute `roi_span = (height - 1) * row_stride + width` with checked arithmetic.
3. Prove `offset <= source.data_size` and `roi_span <= source.data_size - offset`.
4. Set the normalized plane data pointer to `source.data + offset`.
5. Preserve `row_stride`.
6. Set the normalized plane `data_size` to exactly `roi_span`, not the remainder of the source
   buffer.
7. Set normalized ImageView width and height to the region's stored width and height.
8. Preserve pixel format and `orientation_degrees`.

Normalization performs no allocation proportional to image size, pixel read, pixel write, pixel
copy, rotation, or geometry transformation. Padding between ROI rows may remain addressable because
the original stride is preserved; bytes before the first ROI pixel and after the last ROI pixel are
not exposed by the normalized span.

## 7. Orientation and plugin routing

Orientation describes the clockwise rotation required to present stored coordinates upright. ROI
is always selected before orientation. M1 does not rotate pixels, swap normalized stored width and
height, or return oriented geometry.

- Orientation 0 may be sent to every otherwise compatible M0 or M1 plugin.
- Non-zero orientation is sent only to a plugin declaring
  `AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA`.
- A plugin without that flag is skipped; it is not called with metadata it did not advertise.
- If all plugins are skipped, decode returns `NO_SYMBOL` with a non-null, empty ResultSet.
- The owned Mock plugin will declare the flag and continue returning deterministic `NO_SYMBOL`
  without inspecting pixels.

Plugin maximum width and height are compared with the normalized stored ROI dimensions. The plugin
ABI function table and decode callback signature remain unchanged.

## 8. Bounded call-local workspace

The internal workspace contract is:

- exactly one workspace per synchronous decode call;
- a 1 MiB hard capacity, allocated outside the thread stack;
- no sharing or reuse across concurrent calls or Scanner instances;
- checked bump allocation with power-of-two alignment no greater than
  `alignof(max_align_t)`;
- zero-size or invalid-alignment allocation fails without moving the cursor;
- allocation rounds up and advances the cursor only after checked addition proves capacity;
- `mark` returns the current cursor; `rewind` accepts only a mark at or before the current cursor;
- `reset` returns the cursor to zero and does not change capacity;
- workspace exhaustion returns `LIMIT_EXCEEDED`; failure to create its backing storage returns
  `OUT_OF_MEMORY`.

The workspace may hold normalized plane/view objects, a bounded compatible-plugin dispatch list,
and later a bounded trace builder. Any result that survives decode is copied into ResultSet-owned
storage before workspace destruction. No workspace, allocator, span implementation, or memory
resource crosses the public or plugin ABI.

## 9. Status and ownership rules

| Condition | Status |
|---|---|
| Null/short structure, partial claimed nested region, unknown orientation, zero-sized present ROI, non-zero known flags/reserved field | `INVALID_ARGUMENT` |
| Coordinate/span overflow, dimensions or span above a fixed limit, workspace exhaustion | `LIMIT_EXCEEDED` |
| Workspace backing allocation failure | `OUT_OF_MEMORY` |
| No compatible plugin or all plugins report no symbol | `NO_SYMBOL` with owned empty ResultSet |

Input pixels, ScanOptions, Region, and normalized views are borrowed only for the synchronous call.
Output handles are nulled before validation. ResultSet ownership, null release, TLS last-error
privacy, cancellation, timeout, and plugin-result-copying behavior remain unchanged.

## 10. Required tests before public integration

### ABI and compatibility

- Preserve every M0 manifest fact and all four M0/current compatibility directions.
- Add per-platform facts for Region, the extended ScanOptions, orientation constants, and the
  capability flag only when the public header changes.
- Test every complete-field boundary and every one-byte-short boundary in outer and nested
  `struct_size` values.
- Verify unknown, well-formed tails are ignored and malformed claimed tails are rejected.

### Image, ROI, and orientation

- Full image, one pixel, edge-touching region, padded stride, minimum native span, maximum legal
  dimensions, and all four orientations.
- Zero width/height, out-of-bounds coordinates, addition/multiplication overflow, short source span,
  non-zero flags, invalid orientation, and 64 MiB boundaries.
- Exact normalized data pointer, width, height, stride, and `data_size == roi_span`.
- An instrumented conformance plugin proves the host does not copy or inspect pixels; sanitizer or
  guarded-memory variants are used where locally available.
- Capability routing proves orientation-0 M0 plugin compatibility and deterministic skipping for
  unsupported non-zero orientation.

### Workspace and concurrency

- Alignment, exact capacity, one-byte exhaustion, invalid alignment, zero size, mark/rewind, reset,
  arithmetic overflow, and backing allocation failure.
- Concurrent calls receive distinct workspaces under reentrant, instance-serial, and global-serial
  plugin models.
- ResultSet data remains valid after workspace, Scanner, Runtime, and plugin teardown.

## 11. Next implementation boundary

The next safe slice implements only internal checked arithmetic, `NormalizedImage`/region
normalization, `BoundedWorkspace`, and direct unit/fuzz-smoke tests. It must not yet modify:

- `include/aibc/**` or any export allowlist, `.def`, or ELF version script;
- plugin capabilities, Mock plugin behavior, or plugin dispatch;
- CLI, Worker, MCP, JSON Schema, protocol versions, or product version;
- fixture format, image-file support, dependencies, or barcode algorithms.

That slice is complete only when the existing M0 compatibility suite remains green in all locally
available native matrices and the new internal boundary tests pass under ASan+UBSan where available.
