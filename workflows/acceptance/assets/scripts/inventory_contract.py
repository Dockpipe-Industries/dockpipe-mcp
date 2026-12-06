"""Verify the installed adapter workflow exposes the legacy tool inventory."""

import functools
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import os
import secrets
import shutil
import ssl
import subprocess
import threading

from modern_contract import verify_clients


class CatalogServer(ThreadingHTTPServer):
    def __init__(self, handler, tls):
        super().__init__(("127.0.0.1", 0), handler)
        self.tls = tls

    def process_request_thread(self, request, client_address):
        try:
            request.settimeout(5)
            secure_request = self.tls.wrap_socket(request, server_side=True)
        except OSError:
            self.shutdown_request(request)
            return

        super().process_request_thread(secure_request, client_address)


def archive_digest(archive):
    digest = hashlib.sha256()
    with archive.open("rb") as stream:
        for chunk in iter(lambda: stream.read(64 << 10), b""):
            digest.update(chunk)
    return digest.hexdigest()


def install_package(root, environment, runner, archive, consumer):
    digest, filename = archive.with_name(archive.name + ".sha256").read_text(encoding="ascii").split()
    if filename != archive.name or archive_digest(archive) != digest:
        raise RuntimeError("The workflow archive failed checksum verification")

    store = root / "catalog"
    store.mkdir()
    shutil.copyfile(archive, store / filename)
    version = filename.removeprefix("dockpipe-workflow-dockpipe-mcp-").removesuffix(".tar.gz")
    entry = {"name": "dockpipe-mcp", "version": version, "tarball": filename,
             "sha256": digest, "size_bytes": archive.stat().st_size}
    manifest = {"schema": 1, "packages": {"workflows": [entry]}}
    (store / "catalog.json").write_text(json.dumps(manifest), encoding="utf-8")

    handler = functools.partial(SimpleHTTPRequestHandler, directory=str(store))
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(root / "server.crt", root / "server.key")
    with CatalogServer(handler, tls) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            catalog = f"https://127.0.0.1:{server.server_port}/catalog.json"
            subprocess.run(
                [str(runner), "package", "install", "--remote", catalog, "--kind", "workflow",
                 "--name", "dockpipe-mcp", "--sha256", digest],
                cwd=consumer, env={**environment, "SSL_CERT_FILE": str(root / "ca.crt")},
                check=True, timeout=45,
            )
        finally:
            server.shutdown()
            thread.join()


def index(client):
    client.connect()
    tools = {}
    arguments = {}
    for _ in range(16):
        page, cursor = client.tool_page(arguments)
        for tool in page:
            name = tool["name"]
            if name in tools:
                raise RuntimeError(f"Tool discovery returned a duplicate descriptor for {name}")
            tools[name] = tool
        if not cursor:
            return tools
        arguments = {"cursor": cursor}
    raise RuntimeError("Tool discovery exceeded the fixture page limit")


def verify_inventory(fixture, root, runtime, archive):
    root.mkdir(mode=0o700)
    fingerprint = fixture.create_certificates(root)
    caller = secrets.token_hex(24)
    operator = secrets.token_hex(24)
    environment = {
        **os.environ,
        "DOCKPIPE_MCP_TOKEN": caller,
        "DOCKPIPE_API_TOKEN": caller,
        "DOCKPIPE_API_OPERATOR_TOKEN": operator,
        "DOCKPIPE_GLOBAL_ROOT": str(root / "global"),
    }
    workspace = root / "workspace"
    workspace.mkdir(mode=0o700)
    config = root / "capabilities.json"
    config.write_text(json.dumps({
        "enable": fixture.CAPABILITIES,
        "scoped_remote_state": str(root / "scoped"),
    }), encoding="utf-8")
    runtime_args = [
        str(runtime), "workflow", "serve", "--workdir", str(workspace), "--capabilities-file", str(config),
        "--allow-submitted-workflows", "--allow-cli-invocations", "--run-store", str(root / "run-state"),
    ]
    expected_file = Path(__file__).with_name("legacy-tool-descriptors.sha256.json")
    baseline = json.loads(expected_file.read_text(encoding="utf-8"))

    tls = ssl.create_default_context(cafile=root / "ca.crt")
    tls.load_cert_chain(root / "client.crt", root / "client.key")
    consumer = root / "consumer"
    consumer.mkdir()
    install_package(root, environment, runtime, archive, consumer)

    with fixture.listener(root, environment, "dockpipe", runtime_args, "http") as (runtime_origin, port):
        host_args = [
            str(runtime), "--workdir", str(consumer), "--workflow", "dockpipe-mcp", "--",
            str(root / "server.crt"), str(root / "server.key"), str(root / "ca.crt"),
            fingerprint, str(port),
        ]
        with fixture.listener(root, environment, "packaged-adapter", host_args, "https") as (origin, tls_port):
            fixture.verify_peer_policy(tls_port, root, caller)
            descriptors = index(fixture.ServiceClient(origin, caller, tls, {}, True, runtime_origin))
            standalone = {
                name: hashlib.sha256(json.dumps(descriptor, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
                for name, descriptor in descriptors.items()
            }
            verify_clients(fixture, origin, runtime_origin, tls, caller, operator)

    missing = sorted(baseline.keys() - standalone.keys())
    extra = sorted(standalone.keys() - baseline.keys())
    changed = sorted(name for name in baseline.keys() & standalone.keys() if baseline[name] != standalone[name])
    if missing or extra or changed:
        raise RuntimeError(f"Tool inventory differs. Missing: {missing}. Extra: {extra}. Changed: {changed}.")
    print(f"All {len(baseline)} MCP tool descriptors from the installed package match the legacy runtime baseline")
