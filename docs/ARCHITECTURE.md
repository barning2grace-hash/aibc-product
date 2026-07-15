# AIBC Product Architecture

## 1. Two-plane architecture

### Data plane: deterministic barcode runtime
- `aibc_core`: image views, candidates, geometry, soft observations, decoders, validation, fusion.
- `aibc_c_api`: stable C ABI.
- `aibc_cpp`: C++ convenience wrapper.
- `aibc_plugin_host`: decoder plugin lifecycle and optional process isolation.
- `aibc_hanxin_plugin`: adapter for the authorized Han Xin SDK.
- `aibc_ai_plugin`: optional detector/rectifier/soft-sampler model runtime.
- `aibc_cli`: composable, deterministic JSON/JSONL command line.
- `aibc_worker`: long-lived local process for crash isolation and repeated requests.

### Agent/control plane
- `aibc_mcp`: MCP adapter.
- Local mode: stdio.
- Remote mode: Streamable HTTP behind authentication, quota and tenant isolation.
- Heavy artifacts are exposed as resources, not embedded in every tool result.

MCP must be replaceable without rebuilding the native SDK.

## 2. Decode pipeline

```text
ImageView
  -> input validation
  -> luminance/plane view
  -> candidate generation
       classic detector
       optional AI detector
  -> geometry hypotheses
  -> symbology routing
       native linear decoders
       native matrix decoders
       Han Xin plugin
  -> soft sampling
       SoftEdge for 1D
       SoftModule for 2D
  -> deterministic parsing/ECC/checksum
  -> result normalization
  -> spatial/content fusion
  -> calibrated confidence
  -> diagnostics and replay trace
```

## 3. Core data types

- `ImageView`: non-owning pixels, dimensions, plane pointers, row strides, pixel format, orientation.
- `Region`: bounded ROI.
- `GeometryHypothesis`: polygon, orientation, residuals, source.
- `SoftEdge`: position, polarity, strength, uncertainty.
- `SoftModule`: black probability, contrast, sample uncertainty, geometry uncertainty.
- `Candidate`: region, likely symbologies, detector score.
- `DecodedSymbol`: raw bytes, optional text view, symbology, geometry, validation, confidence, warnings.
- `Trace`: stage timings, selected hypotheses, failure reason, hashes; no sensitive pixels by default.

## 4. Decoder interfaces

Internal native decoders implement a C++ interface and are compiled into the core. External/proprietary decoders use the C plugin ABI.

A decoder must declare:
- supported symbologies;
- supported pixel/observation inputs;
- deterministic or model-assisted behavior;
- thread model;
- maximum dimensions/payload;
- geometry fidelity;
- checksum/ECC metadata capability;
- cancellation and timeout behavior.

## 5. Han Xin integration

The Han Xin SDK is a capability plugin, not a core dependency.

The adapter:
- maps AIBC image views to the vendor SDK without exposing vendor types;
- normalizes Han Xin results to AIBC schemas;
- declares platform and thread limitations;
- records the vendor SDK version only in internal diagnostics/SBOM;
- can run in a worker process when stability or licensing requires isolation;
- is covered by conformance tests derived from ISO/IEC 20830 and owned test data.

The core remains functional if the plugin is missing.

## 6. AI architecture

AI plugins may provide:
- barcode/region probability maps;
- corners, centerlines, orientation;
- deblur/rectification parameters;
- module/edge probabilities;
- quality flags and uncertainty.

AI plugins must not return final trusted payloads. Payloads are accepted only after deterministic symbology structure, checksum/ECC and parser validation.

Each model has a signed manifest:
- model ID and semantic version;
- SHA-256;
- license;
- training-data provenance summary;
- input normalization;
- supported devices;
- calibration dataset/version;
- fallback policy.

## 7. Public products

- `aibc_sdk`: native C ABI and C++ wrapper.
- `aibc_hanxin_plugin`: optional authorized package.
- `aibc_ai_plugin`: optional model/runtime package.
- `aibc_cli`: local automation.
- `aibc_mcp`: AI integration.
- `aibc_server`: optional remote deployment bundle.

## 8. Portability target

Initial:
- Windows x86-64/ARM64;
- Linux x86-64/ARM64;
- Android ARM64.

Later:
- macOS/iOS;
- embedded Linux;
- WebAssembly where algorithms and licensing permit.

Platform-specific plugins must not reduce portability of the core.
