# Validation

Select an exact executable with `DOCKPIPE_BIN=/absolute/path/to/dockpipe`.
For native builds select the installed PipeLang SDK and its manifest SHA-256
using `PIPELANG_SDK_PREFIX` and `PIPELANG_SDK_MANIFEST_SHA256`. Set
`PIPESERVE_PREFIX` to the installed, pinned PipeServe package and
`DOCKPIPE_MCP_BUILD_DIR` to a dedicated absolute build directory outside the
source tree.

Run the matching DockPipe workflows.

- `workflows/check/config.yml` checks repository wiring and workflow inputs.
- `workflows/build/config.yml` configures and builds the native host.
- `workflows/test/config.yml` runs the timed native contract suite.
- `workflows/package/config.yml` stages and packages the built host.

Record the exact source revision, dependency identities, platform, and tests.
The native route suite and independent two-client runtime acceptance are
separate qualification requirements.

Run `workflows/acceptance/config.yml` with the absolute paths
`DOCKPIPE_MCP_RUNTIME_BIN`, `DOCKPIPE_MCP_HOST_BIN`, and
`DOCKPIPE_MCP_WORKFLOW_ARCHIVE`. Keep the archive’s `.sha256` sidecar beside
it and set `DOCKPIPE_BIN` to the pinned workflow runner. The inventory fixture
starts an isolated HTTPS catalog and uses the candidate runtime CLI to install
the verified archive. It launches the installed workflow by name from a fresh
consumer project, initializes an MCP client, and checks all 129 tool descriptors
against their legacy SHA-256 baselines.

The two-client fixture starts the runtime and adapter as separate processes and
checks that the runtime returns HTTP 404 for `/mcp`. Both adapter launch paths
reject clients without a certificate and clients with a CA-signed but unlisted
certificate. Both exercise per-request MCP with operator approval through the
runtime, then check that the HTTPS listener closes after SIGTERM. Set
`DOCKPIPE_MCP_TEST_CHROMIUM` to a qualified Chromium executable for the Linux
x64 migration replay. The browser fixture checks a REST capture larger than
the adapter response preview and reconstructs the original PNG from paged
reads.

Hosted Linux x64 acceptance builds the backend revision in
`tooling/native-source.lock` through its own build workflow. It verifies and
extracts the compiled workflow package for acceptance. The packaging workflow
also invokes the package by name with `--version` through the Dockpipe runner.
