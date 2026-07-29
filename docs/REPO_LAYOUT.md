# Product Repository Layout

```text
aibc-product/
├── AGENTS.md
├── PLANS.md
├── CMakeLists.txt
├── cmake/
│   ├── warnings.cmake
│   ├── sanitizers.cmake
│   ├── visibility.cmake
│   └── abi_checks.cmake
├── include/aibc/
│   ├── aibc.h
│   ├── aibc.hpp
│   ├── aibc_plugin.h
│   └── aibc_version.h
├── src/
│   ├── c_api/
│   ├── core/
│   ├── image/
│   ├── vision/
│   ├── geometry/
│   ├── signal/
│   ├── ecc/
│   ├── formats/
│   ├── fusion/
│   ├── diagnostics/
│   └── plugin_host/
├── plugins/
│   ├── mock/
│   ├── hanxin/
│   └── ai/
├── apps/
│   ├── aibc-cli/
│   └── aibc-worker/
├── services/
│   └── aibc-mcp/
├── schemas/
│   ├── native/
│   ├── mcp/
│   ├── plugin/
│   └── release/
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── abi/
│   ├── negative/
│   └── fixtures/
├── fuzz/
├── benchmarks/
├── tools/
├── docs/
│   ├── adr/
│   ├── hanxin/
│   ├── plans/
│   └── requirements/
└── .github/workflows/
```

Production native core must not depend on `services/`.

M1.9 adds `packaging/release-policy.v1.json` as the repository-owned release-readiness contract and
`schemas/release/` as its policy/result schema namespace. `packaging/` contains policy only; it is
not an archive output directory and must not contain generated release artifacts.

M1.10 requires `tools/create_source_revision_manifest.py` to write its clean tracked-Git identity
manifest outside the source repository. `tools/check_release_readiness.py` accepts that identity and
an exact three-profile manifest set through additive promotion arguments. Source manifests, install
manifests, external gate records, aggregate digests, archives, signatures, and provenance are
build/promotion outputs, not files owned by `packaging/` or `schemas/`; callers should keep them in
an isolated external evidence directory.

M1.12 adds `schemas/release/github-promotion-collection.v1.schema.json`, the dependency-free
`tools/create_github_promotion_collection.py` generator, and the manual
`.github/workflows/promotion-evidence.yml` producer/aggregator workflow. Generated source manifests,
profile manifests, readiness results, collection records, attestation bundles, and verification
results remain external workflow artifacts and must not be checked into `packaging/` or `schemas/`.
CI-only action/tool pins and licenses are recorded in `docs/CI_DEPENDENCIES.md`.

M2.0 adds `schemas/plugin/` for the decoder-plugin package manifest and integrity-check result,
`tools/check_plugin_package.py` for dependency-free preflight, and `docs/hanxin/` for the blocked
SDK contract audit. These are source contracts and review tooling only. Generated manifests, check
results, vendor SDK artifacts, native binaries, corpus data, license evidence, and SBOM outputs must
remain outside the source tree unless a separately reviewed plan explicitly admits a public,
redistributable artifact. The runtime still loads only an explicitly supplied plugin path.
