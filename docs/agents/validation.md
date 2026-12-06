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

The Linux x64 native candidate uses the same workflows. Set
`DOCKPIPE_MCP_BUILD_NATIVE_HOST=ON` for the build and choose the following
installed inputs.

- `PIPESERVE_PREFIX` and `PIPESERVE_HOST_SHA256` select the host source
  library and its installed `library.json`.
- Set `PIPELANG_LINK_SDK` to the installed directory containing
  `link-sdk.json` and `PIPELANG_LINK_SDK_SHA256` to the manifest's SHA-256.
  Set `PIPELANG_LLC` and `PIPELANG_LINKER` to absolute executable paths.
- `PIPESERVE_NATIVE_PROVIDER` and `PIPESERVE_NATIVE_PROVIDER_SHA256` select
  the installed TLS provider manifest. Set `MCP_CURL_ARCHIVE`,
  `MCP_CURL_ARCHIVE_SHA256`, `MCP_CRYPTO_ARCHIVE`, and
  `MCP_CRYPTO_ARCHIVE_SHA256` to the static archives and their checksums.
  The libcurl installation supplies the static target and headers through
  its CMake package. The build searches the archive directory, its parent,
  and `cmake/CURL` under the archive directory. For `lib/libcurl.a`, the
  usual package location is `lib/cmake/CURL` in the same prefix.

The native distribution and workflow package keep the launcher and
`dockpipe-mcp-native` together. Use the launcher as
`DOCKPIPE_MCP_HOST_BIN` for acceptance. Replay the full acceptance workflow
against a single listener for the repeated wire passes.

Hosted Linux x64 acceptance builds the backend revision in
`tooling/native-source.lock` through its own build workflow. It verifies and
extracts the compiled workflow package for acceptance. The packaging workflow
also invokes the package by name with `--version` through the Dockpipe runner.
