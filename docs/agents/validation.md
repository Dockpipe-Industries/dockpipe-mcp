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

The cross-repository acceptance entrypoint is
`workflows/acceptance/config.yml`. Set `DOCKPIPE_MCP_CONTRACT_DIR` to
the pinned DockPipe wire fixture directory and `DOCKPIPE_MCP_RUNTIME_BIN`
and `DOCKPIPE_MCP_HOST_BIN` to the matching absolute executables. The contract
comes from the runtime revision in `tooling/native-source.lock`, and the workflow
verifies the fixture checksums.
The workflow starts separate loopback processes, uses the embedded DockPipe
task monitor, and runs both initialization-based and per-request MCP clients. Set
`DOCKPIPE_MCP_TEST_CHROMIUM` to a qualified system Chromium executable to
include the browser fixture.
For a DockPipe runtime built with the REST-only listener, set
`DOCKPIPE_MCP_REQUIRE_REST_ONLY_RUNTIME=1` to launch the runtime with the MCP
endpoint disabled and verify the backend returns HTTP 404 for `/mcp`.

Hosted Linux x64 acceptance builds the backend source pinned in
`tooling/native-source.lock` through its own DockPipe build workflow, then
requires HTTP 404 from its MCP endpoint before running the wire fixtures against
the executable extracted from the checksum-verified package. It also compares
every advertised tool descriptor with the pinned legacy runtime. Successful hosted
jobs attach the archive and its SHA-256 file for review.
