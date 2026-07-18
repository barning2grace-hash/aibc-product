#!/usr/bin/env python3
from __future__ import annotations

import argparse
import ctypes
import json
import os
import pathlib
import shutil
import subprocess
import sys


TEXT_SUFFIXES = {".cmake", ".h", ".hpp", ".json", ".md", ".txt"}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run_checked(command: list[str], **kwargs: object) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(
        command,
        check=False,
        capture_output=True,
        text=True,
        timeout=120,
        **kwargs,
    )
    if result.returncode != 0:
        raise AssertionError(
            f"command failed ({result.returncode}): {command[0]}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def reset_work_dir(work_dir: pathlib.Path, build_dir: pathlib.Path) -> None:
    resolved_work = work_dir.resolve(strict=False)
    resolved_build = build_dir.resolve(strict=True)
    require(resolved_work != resolved_build, "refusing to remove the build root")
    require(resolved_build in resolved_work.parents, "work directory escaped the build root")
    if resolved_work.exists():
        shutil.rmtree(resolved_work)
    resolved_work.mkdir(parents=True)


def manifest(
    python: str, tool: pathlib.Path, root: pathlib.Path, output: pathlib.Path
) -> dict[str, object]:
    run_checked(
        [
            python,
            str(tool),
            "--root",
            str(root),
            "--output",
            str(output),
            "--product-version",
            "0.1.0",
        ]
    )
    return json.loads(output.read_text(encoding="utf-8"))


def validate_release_content(
    python: str,
    tool: pathlib.Path,
    source_dir: pathlib.Path,
    policy: pathlib.Path,
    manifest_path: pathlib.Path,
    profile_id: str,
) -> None:
    result = subprocess.run(
        [
            python,
            "-B",
            str(tool),
            "--root",
            str(source_dir),
            "--policy",
            str(policy),
            "--install-manifest",
            str(manifest_path),
            "--profile",
            profile_id,
        ],
        check=False,
        capture_output=True,
        text=True,
        timeout=30,
    )
    require(result.returncode == 2, f"unexpected readiness exit: {result.returncode}")
    require(result.stderr == "", "readiness checker wrote unexpected stderr")
    require(result.stdout.count("\n") == 1, "readiness checker did not emit one JSON line")
    document = json.loads(result.stdout)
    require(document.get("status") == "blocked", "staged content was incorrectly release-ready")
    package_blockers = [
        item
        for item in document.get("blockers", [])
        if str(item.get("code", "")).startswith("PACKAGE_")
        and item.get("scope") == profile_id
    ]
    require(not package_blockers, f"staged content failed release policy: {package_blockers}")
    profile = next(
        (item for item in document.get("profiles", []) if item.get("id") == profile_id),
        None,
    )
    require(profile is not None, "readiness result omitted the selected profile")
    require(profile.get("content_checked") is True, "staged content was not marked checked")
    require(profile.get("content_valid") is True, "staged content was not marked valid")


def find_unique(root: pathlib.Path, name: str) -> pathlib.Path:
    matches = [path for path in root.rglob(name) if path.is_file()]
    require(len(matches) == 1, f"expected one {name}, found {len(matches)}")
    return matches[0]


def msvc_environment(c_compiler: str) -> dict[str, str]:
    environment = os.environ.copy()
    if os.name != "nt" or pathlib.Path(c_compiler).name.casefold() != "cl.exe":
        return environment
    compiler = pathlib.Path(c_compiler).resolve(strict=True)
    vc_directory = next(
        (parent for parent in compiler.parents if parent.name.casefold() == "vc"), None
    )
    require(vc_directory is not None, "could not locate the Visual Studio root")
    vsdevcmd = vc_directory.parent / "Common7" / "Tools" / "VsDevCmd.bat"
    require(vsdevcmd.is_file(), "could not locate VsDevCmd.bat")
    length = ctypes.windll.kernel32.GetShortPathNameW(str(vsdevcmd), None, 0)
    require(length > 0, "could not resolve the short VsDevCmd path")
    buffer = ctypes.create_unicode_buffer(length)
    require(
        ctypes.windll.kernel32.GetShortPathNameW(str(vsdevcmd), buffer, length) > 0,
        "could not resolve the short VsDevCmd path",
    )
    result = subprocess.run(
        [
            "cmd.exe",
            "/d",
            "/s",
            "/c",
            f"call {buffer.value} -arch=x64 -host_arch=x64 >nul && set",
        ],
        check=False,
        capture_output=True,
        text=True,
        timeout=30,
    )
    require(
        result.returncode == 0,
        f"VsDevCmd environment capture failed ({result.returncode}): {result.stderr.strip()}",
    )
    for line in result.stdout.splitlines():
        if "=" not in line or line.startswith("="):
            continue
        name, value = line.split("=", 1)
        environment[name] = value
    return environment


def runtime_environment(
    stage: pathlib.Path, bindir: str, base_environment: dict[str, str]
) -> dict[str, str]:
    environment = base_environment.copy()
    environment.pop("LD_LIBRARY_PATH", None)
    environment.pop("DYLD_LIBRARY_PATH", None)
    if os.name == "nt":
        inherited_path = ""
        for name in list(environment):
            if name.casefold() == "path":
                inherited_path = environment.pop(name)
        environment["PATH"] = str(stage / bindir) + os.pathsep + inherited_path
    return environment


def run_json(command: list[str], environment: dict[str, str]) -> dict[str, object]:
    result = run_checked(command, env=environment)
    require(result.stderr == "", f"unexpected stderr from {command[0]}")
    lines = result.stdout.splitlines()
    require(len(lines) == 1, f"expected one JSON line from {command[0]}")
    return json.loads(lines[0])


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--python", required=True)
    parser.add_argument("--build-dir", required=True, type=pathlib.Path)
    parser.add_argument("--source-dir", required=True, type=pathlib.Path)
    parser.add_argument("--consumer-source", required=True, type=pathlib.Path)
    parser.add_argument("--work-dir", required=True, type=pathlib.Path)
    parser.add_argument("--manifest-tool", required=True, type=pathlib.Path)
    parser.add_argument("--readiness-tool", required=True, type=pathlib.Path)
    parser.add_argument("--release-policy", required=True, type=pathlib.Path)
    parser.add_argument("--release-profile", required=True)
    parser.add_argument("--generator", required=True)
    parser.add_argument("--generator-platform", default="")
    parser.add_argument("--generator-toolset", default="")
    parser.add_argument("--make-program", default="")
    parser.add_argument("--c-compiler", default="")
    parser.add_argument("--cxx-compiler", default="")
    parser.add_argument("--config", default="")
    parser.add_argument("--build-type", default="")
    parser.add_argument("--bindir", required=True)
    args = parser.parse_args()

    build_dir = args.build_dir.resolve(strict=True)
    source_dir = args.source_dir.resolve(strict=True)
    consumer_source = args.consumer_source.resolve(strict=True)
    manifest_tool = args.manifest_tool.resolve(strict=True)
    readiness_tool = args.readiness_tool.resolve(strict=True)
    release_policy = args.release_policy.resolve(strict=True)
    work_dir = args.work_dir.resolve(strict=False)
    reset_work_dir(work_dir, build_dir)
    explicit_config = args.config or args.build_type
    config = explicit_config or "Release"
    is_release_candidate = (
        explicit_config is not None and explicit_config.casefold() == "release"
    )

    stage_a = work_dir / "stage-a"
    stage_b = work_dir / "stage-b"
    for stage in (stage_a, stage_b):
        run_checked(
            [
                args.cmake,
                "--install",
                str(build_dir),
                "--prefix",
                str(stage),
                "--config",
                config,
            ]
        )

    first_path = work_dir / "manifest-a.json"
    second_path = work_dir / "manifest-b.json"
    first = manifest(args.python, manifest_tool, stage_a, first_path)
    second = manifest(args.python, manifest_tool, stage_b, second_path)
    require(first == second, "two staged installs produced different manifests")
    if is_release_candidate:
        require(args.release_profile != "", "unsupported release-policy target")
        validate_release_content(
            args.python,
            readiness_tool,
            source_dir,
            release_policy,
            first_path,
            args.release_profile,
        )

    paths = {str(entry["path"]) for entry in first["files"]}
    required_suffixes = {
        "include/aibc/aibc.h",
        "include/aibc/aibc.hpp",
        "include/aibc/aibc_plugin.h",
        "include/aibc/aibc_version.h",
        "share/aibc/schemas/native/worker-request.v1.1.schema.json",
        "share/aibc/schemas/release/release-policy.v1.schema.json",
        "share/aibc/schemas/release/release-readiness-result.v1.schema.json",
        "share/aibc/schemas/release/release-readiness-result.v1.1.schema.json",
        "share/aibc/schemas/release/source-revision-manifest.v1.schema.json",
        "share/doc/aibc/PACKAGING_AND_LICENSE_READINESS.md",
        "share/doc/aibc/README.md",
        "share/doc/aibc/THIRD_PARTY_NOTICES.md",
    }
    for required in required_suffixes:
        require(any(path.endswith(required) for path in paths), f"missing installed file: {required}")
    require(any(path.endswith("AIBCConfig.cmake") for path in paths), "missing AIBCConfig.cmake")
    require(any(path.endswith("AIBCTargets.cmake") for path in paths), "missing AIBCTargets.cmake")

    forbidden_values = {
        str(source_dir).casefold(),
        source_dir.as_posix().casefold(),
        str(build_dir).casefold(),
        build_dir.as_posix().casefold(),
    }
    forbidden_bytes = {
        encoded
        for value in forbidden_values
        for encoded in (value.encode("utf-8"), value.encode("utf-16-le"))
    }
    for path in stage_a.rglob("*"):
        if not path.is_file():
            continue
        payload = path.read_bytes().lower()
        require(
            not any(value in payload for value in forbidden_bytes),
            f"source/build path leaked in {path.name}",
        )
        if path.suffix.casefold() in TEXT_SUFFIXES:
            text = path.read_text(encoding="utf-8").casefold()
            require(not any(value in text for value in forbidden_values), f"path leaked in {path.name}")
            if path.suffix.casefold() == ".cmake":
                require("aibc_core" not in text, f"private target leaked in {path.name}")

    consumer_build = work_dir / "consumer-build"
    configure = [
        args.cmake,
        "-S",
        str(consumer_source),
        "-B",
        str(consumer_build),
        "-G",
        args.generator,
        f"-DCMAKE_PREFIX_PATH={stage_a}",
        f"-DCMAKE_BUILD_TYPE={config}",
    ]
    if args.generator_platform:
        configure.extend(["-A", args.generator_platform])
    if args.generator_toolset:
        configure.extend(["-T", args.generator_toolset])
    if args.make_program:
        configure.append(f"-DCMAKE_MAKE_PROGRAM={args.make_program}")
    if "Visual Studio" not in args.generator:
        if args.c_compiler:
            configure.append(f"-DCMAKE_C_COMPILER={args.c_compiler}")
        if args.cxx_compiler:
            configure.append(f"-DCMAKE_CXX_COMPILER={args.cxx_compiler}")
    consumer_environment = msvc_environment(args.c_compiler)
    run_checked(configure, env=consumer_environment)
    run_checked(
        [args.cmake, "--build", str(consumer_build), "--config", config, "--parallel"],
        env=consumer_environment,
    )

    executable_suffix = ".exe" if os.name == "nt" else ""
    environment = runtime_environment(stage_a, args.bindir, consumer_environment)
    for name in ("aibc_installed_c", "aibc_installed_cpp"):
        executable = find_unique(consumer_build, name + executable_suffix)
        run_checked([str(executable)], env=environment)

    cli = stage_a / args.bindir / ("aibc" + executable_suffix)
    worker = stage_a / args.bindir / ("aibc-worker" + executable_suffix)
    require(cli.is_file(), "installed CLI missing")
    require(worker.is_file(), "installed Worker missing")
    plugin = find_unique(stage_a, "aibc_mock_decoder" + (".dll" if os.name == "nt" else ".so"))

    capabilities = run_json(
        [str(cli), "capabilities", "--plugin", str(plugin.resolve()), "--json"], environment
    )
    require(capabilities.get("schema_version") == "1.1", "installed CLI schema mismatch")
    require(capabilities.get("status") == "ok", "installed CLI capabilities failed")
    self_test = run_json(
        [str(cli), "self-test", "--plugin", str(plugin.resolve()), "--json"], environment
    )
    require(self_test.get("status") == "ok", "installed CLI self-test failed")

    request = (
        '{"protocol_version":"1.1","request_id":"install-smoke","method":"shutdown"}\n'
    )
    worker_result = subprocess.run(
        [str(worker)],
        input=request,
        check=False,
        capture_output=True,
        text=True,
        timeout=10,
        env=environment,
    )
    require(worker_result.returncode == 0, "installed Worker shutdown failed")
    require(worker_result.stderr == "", "installed Worker wrote unexpected stderr")
    worker_lines = worker_result.stdout.splitlines()
    require(len(worker_lines) == 1, "installed Worker did not emit exactly one JSONL response")
    response = json.loads(worker_lines[0])
    require(response.get("protocol_version") == "1.1", "installed Worker protocol mismatch")
    require(response.get("request_id") == "install-smoke", "installed Worker request ID mismatch")
    require(response.get("result", {}).get("status") == "ok", "installed Worker status mismatch")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
