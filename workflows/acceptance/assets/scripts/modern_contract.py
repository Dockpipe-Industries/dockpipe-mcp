"""Black-box coverage for per-request MCP against a separate DockPipe runtime."""

import json
import os
import secrets
import ssl
import time

VERSION = "2026-07-28"
META = {
    "io.modelcontextprotocol/protocolVersion": VERSION,
    "io.modelcontextprotocol/clientInfo": {"name": "dockpipe-modern-fixture", "version": "1"},
    "io.modelcontextprotocol/clientCapabilities": {},
}


def verify_modern(fixture, root, runtime, host):
    root.mkdir(mode=0o700)
    fingerprint = fixture.create_certificates(root)
    workspace = root / "workspace"
    workspace.mkdir(mode=0o700)
    caller = secrets.token_hex(24)
    operator = secrets.token_hex(24)
    environment = {
        **os.environ,
        "DOCKPIPE_MCP_TOKEN": caller,
        "DOCKPIPE_API_TOKEN": caller,
        "DOCKPIPE_API_OPERATOR_TOKEN": operator,
        "DOCKPIPE_GLOBAL_ROOT": str(root / "global"),
    }
    capabilities = root / "capabilities.json"
    capabilities.write_text(json.dumps({"enable": ["system"]}), encoding="utf-8")
    runtime_args = [
        str(runtime), "workflow", "serve", "--workdir", str(workspace), "--allow-submitted-workflows",
        "--capabilities-file", str(capabilities), "--run-store", str(root / "run-state"),
    ]
    tls = ssl.create_default_context(cafile=root / "ca.crt")
    tls.load_cert_chain(root / "client.crt", root / "client.key")
    with fixture.listener(root, environment, "dockpipe", runtime_args, "http") as (runtime_origin, backend_port):
        host_args = [
            str(host), str(root / "server.crt"), str(root / "server.key"), str(root / "ca.crt"),
            fingerprint, str(backend_port),
        ]
        with fixture.listener(root, environment, "pipeserve", host_args, "https") as (origin, _):
            verify_clients(fixture, origin, runtime_origin, tls, caller, operator)


def verify_clients(fixture, origin, runtime_origin, tls, caller, operator):
    class ModernClient(fixture.ServiceClient):
        def __init__(self, bearer):
            super().__init__(origin, bearer, tls, {}, True, runtime_origin)
            self.protocol = VERSION

        def call(self, method, parameters, label=None):
            headers = [("Mcp-Method", method)]
            if method == "tools/call":
                headers.append(("Mcp-Name", parameters["name"]))
            previous = self.opener.addheaders
            self.opener.addheaders = [*previous, *headers]
            try:
                result, response_headers = super().call(method, {**parameters, "_meta": META}, label)
                if "error" not in result:
                    fixture.require(result.get("resultType") == "complete", f"{method} omitted the result type")
                    fixture.require("io.modelcontextprotocol/serverInfo" in result.get("_meta", {}),
                                    f"{method} omitted the server identity")
                fixture.require("Mcp-Session-Id" not in response_headers, "per-request MCP set a session cookie")
                return result, response_headers
            finally:
                self.opener.addheaders = previous

    first = ModernClient(caller)
    discovered, _ = first.call("server/discover", {})
    fixture.require(VERSION in discovered["supportedVersions"] and "tools" in discovered["capabilities"],
                    "the adapter did not advertise per-request tool support")
    cursor = {}
    names = set()
    for _ in range(16):
        page, _ = first.call("tools/list", cursor)
        names.update(tool["name"] for tool in page["tools"])
        if "nextCursor" not in page:
            break
        cursor = {"cursor": page["nextCursor"]}
    fixture.require({"dockpipe.workflow.validate", "dockpipe.workflow.run", "dockpipe.system.snapshot"} <= names,
                    "per-request discovery lost fixed tools or the live REST registry")

    submitted = {"yaml": "name: modern-fixture\nsteps:\n  - kind: host\n    cmd: 'printf modern-rest-marker'\n"}
    review = first.tool("dockpipe.workflow.validate", submitted)
    fixture.require(bool(review.get("revision_id")), "workflow validation did not return a revision")

    approver = fixture.ServiceClient(origin, operator, tls, {}, True, runtime_origin)
    approval, _ = approver.request("POST", "/api/v1/approvals", "per-request REST approval", {
        "revision_id": review["revision_id"], "digest": review["digest"],
    }, expected_status=201)
    started = first.tool("dockpipe.workflow.run", {
        "revision_id": review["revision_id"], "target": "local", "approval_id": approval["id"],
        "idempotency_key": secrets.token_hex(16),
    })
    restarted = ModernClient(caller)
    deadline = time.monotonic() + 10
    reference = {"run_id": started["id"]}
    while time.monotonic() < deadline:
        final = restarted.tool("dockpipe.run.get", reference)
        if final["status"] != "running":
            break
        time.sleep(0.05)
    else:
        raise RuntimeError("the per-request MCP run did not finish")

    job = restarted.tool("dockpipe.run.monitor", {**reference, "summary": True})["result"]
    fixture.require(final["id"] == started["id"] and final["status"] == "succeeded" and
                    "modern-rest-marker" in final["output"] and job["id"] == final["id"] and job["status"] == "success",
                    "a fresh per-request client did not recover the embedded monitor and result")
    print("Per-request MCP discovery, REST approval, workflow start and second-client monitor passed")
