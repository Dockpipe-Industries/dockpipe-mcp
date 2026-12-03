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
