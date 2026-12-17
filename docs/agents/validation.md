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
`DOCKPIPE_MCP_RUNTIME_BIN`, `DOCKPIPE_MCP_HOST_BIN`,
`DOCKPIPE_MCP_WORKFLOW_ARCHIVE`, and `DOCKPIPE_MCP_TEST_CHROMIUM`.
Select the browser executable from a runtime-supported installation path.
Keep the workflow archive’s `.sha256` sidecar beside it.

Linux host tests require Python 3 and the OpenSSL command. The listener test
checks mismatched keys before readiness, verifies peer policy, exercises repeated
nonempty replies, and checks that SIGTERM closes the listener. The native build
runs 1,024 requests against a single listener. Use the SDK revision selected in
`tooling/native-source.lock` and its matching link SDK for request buffer
reclamation across async suspension points (PipeLang #188).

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

Build the compiled replay through `workflows/acceptance/replay-build/config.yml`.
In CI, the build verifies the PipeLang and PipeServe source revisions in
`tooling/native-source.lock` before building the runner and native client
dependencies. The MCP-owned fixtures, build commands, and qualification driver live under
`workflows/acceptance`. They consume the shared client and provider tooling
from the pinned [PipeServe #27](https://github.com/Dockpipe-Industries/pipeserve/pull/27).
The replay SDK pin selects the exact [PipeLang #194](https://github.com/Dockpipe-Industries/pipelang/pull/194)
head. It provides the compiler budget option and generated codecs for JSON-RPC
envelopes with dynamic payloads. The replay build applies its budget profile
only to the MCP replay and scenario projects.
The build emits `DOCKPIPE_MCP_REPLAY_BUNDLE` and
`DOCKPIPE_MCP_REPLAY_MANIFEST_SHA256` into the CI environment.

For local replay, set those two inputs to an explicitly selected bundle and its
verified manifest SHA-256. Put the compiled `native-build` driver at the bundle
root and the six fixture executables under `fixtures/`. The checksum inventory
is generated from the bundle root.

```sh
sha256sum native-build fixtures/McpFixture fixtures/McpReplay fixtures/CatalogPeer \
  fixtures/BrowserPeer fixtures/FixtureRegistry fixtures/FixtureCli > manifest.sha256
```

The replay runs direct and installed MCP inventory against the same 129 legacy
descriptor checksums. It also checks legacy and per-request workflows, reviewed
CLI and registry controls, and reconstructs a Chromium screenshot across MCP
and REST. The installed check starts a fresh consumer project and installs
the checksum-verified archive from a private HTTPS catalog.

Hosted Linux x64 acceptance builds the runtime revision in
`tooling/native-source.lock`, extracts the checksum-verified workflow package,
and runs the MCP-owned replay with Chromium enabled. The replay verifies
the retained descriptor pins directly. The shipped workflow package launches the host
directly and decodes DockPipe’s argument vector in PipeLang.
