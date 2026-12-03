"""Compare advertised tools and JSON schemas with the pinned legacy MCP host."""

import json
import os
import secrets
import ssl


def index(client):
    client.connect()
    tools = {}
    arguments = {}
    for _ in range(16):
        result, _ = client.call("tools/list", arguments)
        for tool in result["tools"]:
            name = tool["name"]
            if name in tools:
                raise RuntimeError(f"Tool discovery returned a duplicate descriptor for {name}")
            tools[name] = tool
        if not result.get("nextCursor"):
            return tools
        arguments = {"cursor": result["nextCursor"]}
    raise RuntimeError("Tool discovery exceeded the fixture page limit")


def verify_inventory(fixture, legacy_listener, root, runtime, host):
    root.mkdir(mode=0o700)
    fingerprint = fixture.create_certificates(root)
    caller = secrets.token_hex(24)
    operator = secrets.token_hex(24)
    environment = {
        **os.environ,
        "DOCKPIPE_MCP_TOKEN": caller,
        "DOCKPIPE_MCP_OPERATOR_TOKEN": operator,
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
        str(runtime), "mcp", "serve", "--workdir", str(workspace), "--capabilities-file", str(config),
        "--allow-submitted-workflows", "--allow-cli-invocations",
    ]
    with legacy_listener(root, environment, "legacy-inventory", runtime_args, "http") as (origin, _):
        baseline = index(fixture.ServiceClient(origin, caller, None, {}, True))

    tls = ssl.create_default_context(cafile=root / "ca.crt")
    tls.load_cert_chain(root / "client.crt", root / "client.key")
    with fixture.listener(root, environment, "dockpipe", runtime_args, "http") as (_, port):
        host_args = [
            str(host), str(root / "server.crt"), str(root / "server.key"), str(root / "ca.crt"),
            fingerprint, str(port),
        ]
        with fixture.listener(root, environment, "pipeserve", host_args, "https") as (origin, _):
            standalone = index(fixture.ServiceClient(origin, caller, tls, {}, True))

    missing = sorted(baseline.keys() - standalone.keys())
    extra = sorted(standalone.keys() - baseline.keys())
    changed = sorted(name for name in baseline.keys() & standalone.keys() if baseline[name] != standalone[name])
    if missing or extra or changed:
        raise RuntimeError(f"Tool inventory differs. Missing: {missing}. Extra: {extra}. Changed: {changed}.")
    print(f"All {len(baseline)} MCP tool descriptors match the pinned runtime")
