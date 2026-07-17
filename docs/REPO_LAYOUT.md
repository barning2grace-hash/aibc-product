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
│   └── mcp/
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
│   ├── plans/
│   └── requirements/
└── .github/workflows/
```

Production native core must not depend on `services/`.

M1.9 adds `packaging/release-policy.v1.json` as the repository-owned release-readiness contract and
`schemas/release/` as its policy/result schema namespace. `packaging/` contains policy only; it is
not an archive output directory and must not contain generated release artifacts.
