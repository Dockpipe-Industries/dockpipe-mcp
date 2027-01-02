# Validation

Select an exact executable with `DOCKPIPE_BIN=/absolute/path/to/dockpipe`.
For native builds select the installed PipeLang SDK and its manifest SHA-256
using `PIPELANG_SDK_PREFIX` and `PIPELANG_SDK_MANIFEST_SHA256`. Set
`DOCKPIPE_MCP_BUILD_DIR` to a dedicated absolute build directory outside the
source tree.

Run the matching DockPipe workflows.

- `workflows/check/config.yml` checks repository wiring and workflow inputs.
- `workflows/build/config.yml` stages the single-process PipeLang application.
- `workflows/test/config.yml` builds the independent C++ contracts and runs the timed suite.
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

On Linux x64 and ARM64, run the application build in a fresh directory.
The managed CLI uses `--process-entry --stage application.json`. The stage
must contain `dockpipe-mcp`, `core-tools.v1.json` and `SHA256SUMS` in
`native-bin/`. A second build must use a new output directory. CI checks
process traces for CMake, CTest and CPack in build, test and package.

Supply the locked project and verified native provider described under
[Dispatcher-free application](#dispatcher-free-application). Set
`PIPELANG_LINK_SDK` to the installed directory containing `link-sdk.json`
and `PIPELANG_LINK_SDK_SHA256` to the manifest digest. Set `PIPELANG_LLC`
and `PIPELANG_LINKER` to absolute executable paths.

Run the test workflow before packaging. It verifies the stage, checks CLI
exit codes and both output streams, runs the frozen route and REST contracts,
then exercises the listener. Packaging requires the tested hashes.

- Place the exact PipeServe checkout selected by `tooling/native-source.lock`
  at `.ci-pipeserve`. Only the route test needs its generated server bindings.
- Set `MCP_CURL_ARCHIVE` to the absolute path of the static libcurl archive
  and `MCP_CURL_ARCHIVE_SHA256` to its digest. Use the matching headers
  in the prefix's `include` directory. CI builds this library with the
  pinned curl release's configure script and make.
- Use the staged or extracted `dockpipe-mcp` as `DOCKPIPE_MCP_HOST_BIN`.
  Keep its reviewed asset beside it. Test the relocated native archive and
  installed workflow with the same identities.

Run `workflows/ci/providers/config.yml` before compiling the replay.
This step qualifies the upstream providers in PipeLang's own build environment.
Use the same verified `PIPELANG` checkout at `.ci-pipelang` for the provider and the compiler.
[PipeLang #337](https://github.com/Dockpipe-Industries/pipelang/pull/337)
supplies the provider handoff, header inventory, refusal checks and execution
audits. The same revision supplies link and crypto inputs.
MCP's build, test and package workflows consume prepared inputs.

Build the compiled replay through `workflows/acceptance/replay-build/config.yml`.
Before preparation set `REPLAY_ROOT` to a fresh absolute directory outside the checkout and
`MCP_PROVIDER` to `OpenSSL` or `Rustls`. Both lanes use the OpenSSL digest
comparison binding. Rustls supplies its own copy of the crypto provider.
CI verifies the PipeLang and PipeServe revisions in
`tooling/native-source.lock`. Replay consumes the same verified release
SDK and installed PipeServe client as the host build. Each Linux job
checks out PipeLang for link staging, TLS and crypto provider tooling.
PipeServe supplies the native build driver and source descriptors.
MCP supplies the scenario projects and their compiler budget profile.
The PipeServe pin selects [native Linux provider support](https://github.com/Dockpipe-Industries/pipeserve/pull/39).
Use the same `DOCKPIPE_RUNTIME` revision for the runtime, the
`src/lib/sdk/workflowapi/pipelang` client and its REST fixtures. The current
revision is the [WorkflowApi candidate](https://github.com/Dockpipe-Industries/dockpipe/pull/502).
The native host locks the signed production package `DockPipe.WorkflowApi@0.1.1`.
When updating it, compare the locked source hashes with the pinned client and
regenerate both Linux host bindings. The discovery fixture uses a separate
test registry and keeps its own version.
Repeat qualification at its landing commit before promotion.

The CI step emits `DOCKPIPE_MCP_REPLAY_BUNDLE` and
`DOCKPIPE_MCP_REPLAY_MANIFEST_SHA256` into the CI environment.

For local replay, set those two inputs to an explicitly selected bundle and its
verified manifest SHA-256. Put the compiled `native-build` driver at the bundle
root and the six fixture executables under `fixtures/`. The checksum inventory
is generated from the bundle root.

```sh
sha256sum native-build fixtures/McpFixture fixtures/McpReplay fixtures/CatalogPeer \
  fixtures/BrowserPeer fixtures/FixtureRegistry fixtures/FixtureCli > manifest.sha256
```

The replay runs direct and installed MCP inventory against the same 129 reviewed
JSON descriptors. It also checks legacy and per-request workflows, reviewed
CLI and registry controls, and reconstructs a Chromium screenshot across MCP
and REST. The installed check starts a fresh consumer project and installs
the checksum-verified archive from a private HTTPS catalog.

Before negotiation, the inventory replay uses the allowed TLS identity
without a bearer. It expects an unrelated Origin on `/mcp/other` to return
403, the same path with the correct Origin to return 404 and a request to
`/mcp?probe=1` with the correct Origin to return 401. Check the response
bodies as well as the status. The following authenticated session must
still work on that listener. Repeat with both OpenSSL and Rustls.

The catalog stages the selected archive in a private directory before it
publishes readiness. It runs GNU dd with explicit arguments and a 512 KiB
capture limit per block. The same bytes are fed into PipeLang.Crypto's
incremental SHA-256 provider and stored as fragments. The peer serves those
fragments in 16 KiB TLS writes without reopening the selected archive.
The 16 MiB ceiling applies only to this test catalog. It accommodates the
two native packages while keeping each buffer below the SDK's 1 MiB limit.

Exercise the catalog with an empty input, a wrong digest at one block and
at exactly 16 MiB, and an input one byte beyond that bound. These failures
must occur before installation. Retain the installed package digest check
on the consumer side.

Hosted Linux x64 and ARM64 acceptance builds the runtime revision in
`tooling/native-source.lock`, extracts the checksum-verified workflow package,
and runs the MCP-owned replay with Chromium enabled. The replay verifies
every field of the reviewed descriptors. The shipped workflow package
launches the host directly and decodes DockPipe’s argument vector in PipeLang.

## Restoring the independent SDK

The dependency workflow defaults to the release pinned in
`tooling/native-source.lock`. A clean offline install accepts an absolute
`PIPELANG_SDK_RELEASE_DIR` containing `sdk-release.json` and the matching
`pipelang-sdk-linux-x64.tar.gz` or `pipelang-sdk-linux-arm64.tar.gz`.
The directory supplies bytes only. The lock authenticates the release,
which authenticates the archive and installed manifest. A missing or corrupt
local asset fails the restore without a network retry.

Set `PIPELANG_SHARED_SDK_PROOF` to an absolute installation directory to
reuse it. Warm runs verify the release, installed manifest, verifier and
SDK contents before use. The release restore itself needs no PipeLang
checkout. The provider builds still require their locked sources and a
working user service manager for containment.

## Typed discovery candidate

`discovery/src` contains the PipeLang mapping from DockPipe.WorkflowApi to
MCP. Use its source files alongside `workflows/acceptance/discovery/src` in
an isolated consumer project. The entry is `DockPipe.Mcp.Discovery.Entry.Run`.
Supply the loopback origin, a private test caller file and the destination
for the runtime tools. A failed request must leave no new inventory file.
The candidate is separate from the production dispatcher during parity work.

Use the [consumer manifest](../../workflows/acceptance/discovery/pipelang.json)
and [package lock](../../workflows/acceptance/discovery/pipelang.lock.json)
unchanged. They belong only to the isolated `discovery-test` qualification.
The manifest selects the SDK libraries and requires the `dockpipe` publisher
for DockPipe.WorkflowApi and `pipeserve` for both transitive clients.
Keep registry keys and the catalog floor out of version control.

For a disposable registry, install the client from the locked PipeServe
revision. Package the `src` directories under `share/pipeserve/client`
and `share/pipeserve/client-native` with the PipeServe README. For each
test package, start with the WorkflowApi candidate's package metadata,
set the corresponding PipeServe package name and use the description
`PipeServe installed client fixture`. Set the repository and homepage to
`https://github.com/Dockpipe-Industries/pipeserve`. The first package has
no dependencies. The native package depends on `PipeServe.Client@0.1.0`
from `pipeserve`. Sign both with the test PipeServe publisher. Then sign
the unchanged WorkflowApi candidate from the pinned DockPipe checkout
with the test DockPipe publisher. Use only private local catalog directories.
Never distribute these fixture packages or use their keys for release.

1. Stage the two manifest files and the four PipeLang sources above in
   a private project with a single `src` directory. Supply the test
   registry public key and floor from that registry's administrator.
2. Build with an empty package cache and the selected registry origin.
   Repeat with the same cache. Keep producer source trees unmounted.
3. Remove the origin mount and generated `.pipelang` directory. Build with
   `--offline` using the same cache, SDK, link inputs and TLS provider.
   Compare all three binaries byte for byte and verify the lock is unchanged.
4. Repeat with an independently signed test registry and a new home.
   A different signing key must come from that registry's trusted setup.
   Do not regenerate the lock to accommodate changed package contents.
5. In a fresh home, select a registry containing only the previous native
   client under the same version. Require the new lock to reject it without
   producing an executable. Confirm the previous lock still builds there.

Compare decoded tools by name against the versioned REST capability fixtures
from DockPipe, translating `input_schema` to `inputSchema`. Check every field
including nested schema members. For the full profile, combine that result
with the separately reviewed `contracts/core-tools.v1.json` descriptors.
Check unique names and all 129 entries. In separate disposable copies of
the reviewed JSON, substitute a name for a description, change a nested
input type, remove a tool and add a tool. Require field-specific errors
for the first two cases and count failures for the other two. Also
compile a separate copy that substitutes the name for the description in
the mapper. The comparison must fail without updating any fixture.

This proves the runtime mapping in isolation. The installed host, built-in
feature probes, paging, session handling and direct wire replay still require
the full acceptance workflow before any compatibility path can be removed.

## PipeLang caller verification candidate

Compile `authentication/src/CallerCredential.pipe` and
`workflows/acceptance/caller/src/Entry.pipe` in an isolated project with
entry `Dockpipe.Mcp.Host.Entry.Run`. Use the installed PipeLang.Native library,
the standalone PipeLang.Crypto package with asynchronous one-shot hashing
and PipeLang.Crypto.Comparison. Verify the descriptors and the corresponding
native manifests before linking. Include the platform `environment_value`
operation. Do not link MCP dispatch, the REST SDK or a TLS listener into
this test. Only the synthetic test environment may supply a bearer.

Run the fixture with the following modes and `DOCKPIPE_MCP_TOKEN` settings.
Never use a live credential. Each invocation must return zero.

| Mode | Synthetic setting |
| --- | --- |
| minimum | The 32 ASCII characters `0123456789abcdef0123456789abcdef` |
| maximum | The minimum setting repeated four times without separators |
| invalid | Unset, empty, 31 bytes, 129 bytes, or two minimum settings separated by a space |

Each valid mode checks the exact header, malformed headers, different
digest inputs and recovery after denial. As a negative control, compile a
disposable copy that returns success with true regardless of the digest
comparison. The minimum case must fail on a mismatched caller. Never change
the expected decision to match that copy.

For listener qualification include the verifier source in the host project,
load it before opening the listener, and authenticate after route validation
but before dispatch. Check for the linked comparison operation and CRYPTO_memcmp.
Use a single verified copy of libcrypto for both comparison and any existing
OpenSSL dependency. When Rustls already supplies the pinned full Rust crypto
archive, use that exact provider with the SHA-256 binding. Linking a second
standalone copy can introduce duplicate Rust runtime symbols.

Install the matching PipeLang.Encoding and crypto-stream packages separately.
The compiler archive does not install these packages. Verify each library
and its native dependencies before constructing application references.

## Authenticated lifecycle candidate

Compile `protocol/src` and `protocol/named/src` with the installed PipeLang.Encoding
library and `workflows/acceptance/lifecycle/src`. The fixture supplies rejecting
tool adapters so unexpected dispatch fails the test.
Use the installed PipeServe host library and the pinned Json, Native,
Networking and Tls SDK libraries. The entry is `Dockpipe.Mcp.Host.Entry.Run`.
The isolated executable must link without the MCP dispatcher. Pass the
absolute path to `contracts/lifecycle.v1.json` and one group name per run.

| Group | Required count | Contract |
| --- | ---: | --- |
| transport | 12 | Method, media quality, session and version precedence |
| rpc | 10 | JSON syntax, envelope and ID validation, unknown methods and notifications |
| negotiation | 6 | Version selection, metadata and nesting limits |
| per-request | 5 | Client metadata, method matching and per-request discovery |

Run all four groups. Separate invocations keep the SDK evaluation budget
unchanged. The RPC group also exercises two 4096-byte IDs to check both
reply size limits. The fixture rejects any missing or duplicate case, any
unexpected handoff to the compatibility dispatcher and any difference in
status, media type, Allow header or response bytes. Change each of those
four expected values in separate disposable copies of the first case and
confirm that the transport group fails every time.

Invoke the router only after checking the transport peer, endpoint and
caller. Keep the request reader open through dispatch. Cancellation,
malformed replies and transport failures must never trigger a second call.

## Dispatcher-free application

Run the same check, build, test, package and acceptance workflows in a fresh
build directory. Keep the explicit native build inputs above for the
application and contract tests. Leave `DOCKPIPE_MCP_APPLICATION_REFERENCES`
and its SHA-256 override unset. The workflow rejects injected references
and disabling the native application.

To select a dependency, use `pipelang package add NAME@VERSION --bind-host`
in a private copy of the manifest and lock with a `src` directory. Review
the resulting graph against the signed production catalog. Keep the
publisher SDK identity of the seven releases intact. Do not re-author
package descriptors, file hashes or host identities by hand.

On each architecture, verify the pinned release and installed manifest
first. In a fresh copy of the reviewed project and lock run
`pipelang package bind-host`. Check that both inputs are unchanged and
copy the generated `pipelang.host.json` to `native-host/hosts/linux-x64.json`
or `native-host/hosts/linux-arm64.json` as appropriate. The SDK records the
host, publisher SDK, project and lock digests. Review and commit these files
together. Leave local registry trust and rollback state outside the checkout.

The application build checks the SHA-256 of native-host/package-effects.json
and verifies the dependencies reached by the MCP entry point. For a reviewed
SDK or dependency update, use the same compiler inputs in an isolated build
with --print-package-effects in place of the two package effects arguments.
Capture the compiler JSON before staging any release. Compare both TLS
providers on both architectures, inspect methods and required services,
and check every descriptor against the lock or installed SDK. Review the
JSON and its NativeApplication.pipe pin together. Rebuild with enforcement
before running acceptance tests. This application does not exercise every
public method of the dependencies.

The build copies the manifest, lock and host binding into `$DOCKPIPE_MCP_BUILD_DIR/managed`,
then runs `pipelang build` with a fresh project-relative source root.
The SDK generates `.pipelang/references.json` from the lock during compilation.
The build never updates the lock.
A missing lock stops the build.

Leave `DOCKPIPE_MCP_PACKAGE_ORIGIN` unset for public HTTPS. For a mounted
copy of the locked origin, use its absolute directory. Start with an empty
cache, repeat in a fresh build directory with the same cache, then disconnect
the origin and set `DOCKPIPE_MCP_PACKAGE_ORIGIN=offline`. Compare executables
and verify that an empty offline cache fails. Repeat for OpenSSL and Rustls.

Use the matching provider manifests, Rust target and archive checksums.
Run the direct and installed suites with both TLS providers,
including the browser PNG and mTLS checks. Reject mixed-target manifests
and altered host bindings. Emulated runs are supplementary evidence.

Supply an absolute native manifest path and its independently verified digest.

| Variable | Input |
| --- | --- |
| `DOCKPIPE_MCP_APPLICATION_DEPENDENCIES` | Native dependency manifest for the TLS provider, platform environment, executable path, standard output and cryptographic operations. |
| `DOCKPIPE_MCP_APPLICATION_DEPENDENCIES_SHA256` | Digest of that manifest. |

The application requires matching compiler and link SDKs with async TCP,
UTF-8 ordinal comparison and JSON value input support. The SDK pinned in
`tooling/native-source.lock`
supplies these features. Use locked packages with verified publisher
identities and prove cold, warm and offline consumption.
Never put a temporary registry key into a release.
Missing or incorrect identities must fail the selected build. Inspect
`dockpipe-mcp` for absence of MCP dispatch and curl symbols.
Compare the executable and core contract in both archives to the direct build.

Exercise the seven reads and every submission route with the same caller
through both protocol modes. Check status and body against independent
expectations. Include dropped replies, denial, incorrect IDs, response
overflow and a metadata lookup that disables submission. Count requests
at the REST fixture. Require one POST after successful preflight and none
after failed preflight. Compare PNG content separately from its metadata.

## PipeLang tool listing candidate

The paging sources require the installed WorkflowApi capability snapshot,
the asynchronous PipeServe client and a PipeLang SDK with ordinal UTF-8
comparison. Keep test registry identities separate from release pins until PipeServe
and WorkflowApi have independently distributed versions.

Compile `discovery/paging/src/InventoryCursor.pipe` with
`workflows/acceptance/paging/src/Entry.pipe` and run
`Dockpipe.Mcp.Host.Entry.Run` without arguments. Require 14 checks.
Use `native-host/compiler-budget.json` for the combined listener and its
generated codecs. Keep the default runtime evaluation limits.

For each TLS provider, run the direct executable, relocated native archive
and installed workflow. Confirm the executable and sibling
`core-tools.v1.json` match the inputs byte for byte. A missing or altered
contract must fail before readiness. Use a temporary identity, trusted client
certificate and the same caller for all three REST requests. Never log it.

- Request every page from the full profile. Require all 129 descriptors,
  strict ordinal order, unique names, the reviewed JSON reference and a
  maximum of 65,536 bytes per response. Check that the cursor binds the
  exact registry bytes and both route flags.
- Test legacy and per-request metadata. Check malformed and stale cursors,
  unsigned overflow, an offset past the end and an exact end offset.
- Make either optional route unavailable and then both. Hide only the
  affected families. A stale cursor during that outage must report a
  discovery failure. A definitive 404 permits an invalid-cursor error.
- Reject an unsuccessful registry response or a wrong media type. Never
  retry failed or cancelled discovery through compatibility dispatch.
