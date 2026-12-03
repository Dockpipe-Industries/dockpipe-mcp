# DockPipe MCP

A standalone MCP host for the DockPipe versioned REST API, with a PipeServe
frontend. DockPipe owns approvals, execution, task monitoring, and run state.

The PipeServe host supports initialization-based and per-request Streamable
HTTP clients. See the [architecture](docs/agents/architecture.md) for ownership
and [validation](docs/agents/validation.md) for build and test commands.

Start DockPipe with `dockpipe mcp serve --rest-only --workdir /absolute/workspace
--allow-submitted-workflows` and the desired capability configuration. Then
launch the installed host with the runtime's loopback port.

```sh
dockpipe-mcp server.crt server.key client-ca.crt CLIENT_SHA256 RUNTIME_PORT --port 8443
```

Both processes read the distinct `DOCKPIPE_MCP_TOKEN` and
`DOCKPIPE_MCP_OPERATOR_TOKEN` values from their environment. Connect your MCP
client to `https://127.0.0.1:8443/mcp` with the granted client certificate and
caller credential. The host prints its actual listener address on startup.

Licensed under [Apache-2.0](LICENSE), the same license as DockPipe.
