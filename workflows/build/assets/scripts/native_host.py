"""Build the MCP listener using checksum-pinned installed PipeLang inputs."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile


def digest(path):
    checksum = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(64 * 1024), b""):
            checksum.update(block)
    return checksum.hexdigest()


def verified(path, expected):
    if digest(path) != expected:
        raise ValueError(f"Checksum mismatch for {path}")


def copy_archive(source, destination, expected, operations=()):
    if not source.is_absolute() or source.suffix != ".a":
        raise ValueError(f"Expected an absolute static archive path, got {source}")
    target = destination / source.name
    if target.exists():
        verified(target, expected)
    else:
        shutil.copyfile(source, target)
        verified(target, expected)
    return {"path": target.name, "sha256": expected, "operations": list(operations)}


def prepare_dependencies(inputs, destination):
    verified(inputs.provider, inputs.provider_sha256)
    verified(inputs.curl_build_target, inputs.curl_sha256)
    manifest = json.loads(inputs.provider.read_text(encoding="utf-8"))
    if manifest.get("abi") != "pipelang.native-dependency.v1" or manifest.get("target") != "linux-x64":
        raise ValueError("Expected a Linux x64 PipeLang native dependency provider")

    dependencies = []
    names = set()
    for entry in manifest["archives"]:
        name = entry["path"]
        if Path(name).name != name or name in names:
            raise ValueError(f"Invalid or duplicate provider archive {name}")
        names.add(name)
        dependencies.append(copy_archive(
            inputs.provider.parent / name, destination, entry["sha256"], entry["operations"],
        ))

    dispatch_operations = (
        "dockpipe_mcp_dispatch",
        "dockpipe_mcp_configuration",
        "dockpipe_mcp_validate_identity",
        "dockpipe_mcp_ready",
    )
    for archive, operations in (
        (inputs.application, ()),
        (inputs.dispatch, dispatch_operations),
        (inputs.rest, ()),
        (inputs.sdk / "lib/libpipelang_json_reader.a", ()),
    ):
        if archive.name in names:
            raise ValueError(f"Application archive conflicts with provider archive {archive.name}")
        names.add(archive.name)
        dependencies.append(copy_archive(archive, destination, digest(archive), operations))

    for archive, expected in ((inputs.curl, inputs.curl_sha256), (inputs.crypto, inputs.crypto_sha256)):
        verified(archive, expected)
        if archive.name in names:
            entry = next(item for item in dependencies if item["path"] == archive.name)
            if entry["sha256"] != expected:
                raise ValueError(f"Provider and application disagree on {archive.name}")
        else:
            names.add(archive.name)
            dependencies.append(copy_archive(archive, destination, expected))

    manifest["archives"] = dependencies
    path = destination / "native-dependencies.json"
    path.write_text(json.dumps(manifest, sort_keys=True, indent=2) + "\n", encoding="utf-8")
    return path


def prepare_references(inputs, destination):
    verified(inputs.host_library / "library.json", inputs.host_sha256)
    references = {
        "protocol": "pipelang.source-library-references.v1",
        "libraries": [
            {"sdk_library": name, "sdk_manifest_sha256": inputs.sdk_sha256}
            for name in ("PipeLang.Native", "PipeLang.Networking", "PipeLang.Tls")
        ] + [{
            "root": str(inputs.host_library),
            "descriptor": "library.json",
            "sha256": inputs.host_sha256,
        }],
    }
    path = destination / "source-libraries.json"
    path.write_text(json.dumps(references, sort_keys=True, indent=2) + "\n", encoding="utf-8")
    return path


def build_in(inputs, destination):
    dependencies = prepare_dependencies(inputs, destination)
    references = prepare_references(inputs, destination)

    subprocess.run([
        str(inputs.sdk / "bin" / "pipelang"), "build",
        "--project-root", str(inputs.source),
        "--project-entry", "McpHost.pipe",
        "--source-libraries", str(references),
        "--sdk-prefix", str(inputs.sdk),
        "--sdk-manifest", str(inputs.sdk / "share/pipelang-model/sdk-manifest.json"),
        "--sdk-manifest-sha256", inputs.sdk_sha256,
        "--link-sdk", str(inputs.link_sdk),
        "--link-sdk-sha256", inputs.link_sdk_sha256,
        "--llc", str(inputs.llc),
        "--linker", str(inputs.linker),
        "--native-dependencies", str(dependencies),
        "--native-dependencies-sha256", digest(dependencies),
        "--entry", "Dockpipe.Mcp.Host.McpHost.Run",
        "--target", "linux-x64",
        "--profile", "release",
        "--output", str(inputs.output),
    ], check=True, timeout=120)
    shutil.copyfile(dependencies, inputs.output.parent / "native-dependencies.json")
    shutil.copyfile(references, inputs.output.parent / "source-libraries.json")


def build(inputs):
    inputs.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="native-inputs-", dir=inputs.output.parent) as temporary:
        build_in(inputs, Path(temporary))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("output", "source", "sdk", "link-sdk", "llc", "linker", "host-library", "provider",
                   "curl", "curl-build-target", "crypto", "application", "dispatch", "rest"):
        parser.add_argument(f"--{option}", required=True, type=Path)
    for option in ("sdk", "link-sdk", "host", "provider", "curl", "crypto"):
        parser.add_argument(f"--{option}-sha256", required=True)
    build(parser.parse_args())


if __name__ == "__main__":
    main()
