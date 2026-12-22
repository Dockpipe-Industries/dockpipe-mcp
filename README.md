# Dockpipe MCP

Dockpipe MCP serves initialization-based and per-request Streamable HTTP
clients over mutually authenticated HTTPS. It translates tools into calls to
the Dockpipe workflow REST API. The runtime owns approvals, workflow
execution, task monitoring, and run state.

## Start the runtime and adapter

Set distinct `DOCKPIPE_API_TOKEN` and `DOCKPIPE_API_OPERATOR_TOKEN` credentials
in the runtime environment. Start the service with the desired workspace and
capability configuration.

```sh
dockpipe workflow serve --workdir /absolute/workspace --allow-submitted-workflows
```

The runtime prints its loopback HTTP address. In the adapter environment, set
`DOCKPIPE_MCP_TOKEN` to the runtime caller credential. Give the operator
credential only to the runtime and the client responsible for approvals.

With the platform's `dockpipe-mcp` workflow package installed, launch it with
the server certificate and key, client CA certificate, lowercase SHA-256
fingerprint of the client certificate, and runtime port.

```sh
dockpipe --workflow dockpipe-mcp -- /path/server.crt /path/server.key /path/client-ca.crt CLIENT_SHA256 RUNTIME_PORT --port 8443
```

The native distribution also offers the `dockpipe-mcp` executable with the
same arguments. Connect the MCP client to `https://127.0.0.1:8443/mcp` with
the granted client certificate and caller credential. Send REST approval
requests directly to the runtime's loopback address.

If an exchange ends before you receive an acknowledgement, check the runtime’s
run or workflow records before retrying a mutation. Cancelling the exchange
does not undo an operation that DockPipe has already accepted.

## Build and install the workflow package

Run the build, test, and package workflows with the inputs in
[validation](docs/agents/validation.md). Packaging creates a native archive,
a Dockpipe workflow package named `dockpipe-workflow-dockpipe-mcp-0.1.0.tar.gz`,
and SHA-256 checksums for both. Select the artifact for the consuming host's
OS and CPU. Install it from a platform catalog that publishes the workflow
archive, using the catalog URL and the archive’s SHA-256.

```sh
dockpipe package install --remote "$CATALOG_URL" --kind workflow --name dockpipe-mcp --sha256 "$ARCHIVE_SHA256"
```

Licensed under [Apache-2.0](LICENSE).
