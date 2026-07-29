#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import pathlib


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=pathlib.Path)
    args = parser.parse_args()
    root = args.root.resolve(strict=True)

    package = json.loads((root / "services/aibc-mcp/package.json").read_text(encoding="utf-8"))
    manifest = json.loads(
        (root / "services/aibc-mcp/release-manifest.json").read_text(encoding="utf-8")
    )
    require(manifest["adapter_version"] == package["version"], "adapter version drift")
    require(manifest["adapter_version"] == "0.1.0", "unexpected adapter version")
    require(manifest["mcp_spec_revision"] == "2025-11-25", "unexpected MCP revision")
    require(manifest["worker_protocol_version"] == "1.1", "Worker release revision is stale")
    require(
        manifest["schema_versions"]
        == {"barcode.capabilities": "1.1", "barcode.decode": "1.1"},
        "MCP schema release revisions are stale",
    )

    required = (
        "schemas/native/worker-request.v1.1.schema.json",
        "schemas/native/worker-response.v1.1.schema.json",
        "schemas/mcp/barcode.capabilities.output.v1.1.schema.json",
        "schemas/mcp/barcode.decode.input.v1.1.schema.json",
        "schemas/mcp/barcode.decode.output.v1.1.schema.json",
    )
    for relative in required:
        require((root / relative).is_file(), f"missing released schema: {relative}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
