# MCP tool contracts

`core-tools.v1.json` defines the fixed MCP tool descriptors and their input and
output schemas. The host combines them with the capability registry published
by the connected Dockpipe runtime. Discovery probes the runtime for optional
command and environment-apply support.

The inventory fixture initializes the installed workflow package and pages
through its advertised tools. Both delivery modes compare all 129 enabled
tools with the same reviewed JSON reference. A mismatch identifies the
tool and field. Keep schema and description changes visible in review.

## Full-profile reference

The [readable inventory](../workflows/acceptance/assets/scripts/tool-descriptors.v1.json)
records the expected MCP objects by name. It has two independent inputs.

* The 115 runtime capabilities came from an authenticated GET of
  `/api/v1/capabilities` on Linux x64 using DockPipe
  [ee6c7096](https://github.com/Dockpipe-Industries/dockpipe/blob/3122949bc76583e7c7daa002a9803640e28a1244/src/lib/application/internal/workflowapi/capability.go).
  The [Go client](https://github.com/Dockpipe-Industries/dockpipe/blob/3122949bc76583e7c7daa002a9803640e28a1244/src/lib/sdk/workflowapi/capability.go)
  defines the three REST fields. The expected MCP mapping keeps the name and
  description and exposes the complete `input_schema` value as `inputSchema`.
* The other 14 entries came from [the fixed tool contracts](core-tools.v1.json)
  at MCP revision `e5cde3f7bf3f44b325769c4c9a19808674eb5d1a`. The full
  profile includes command and environment-apply support.

The [WorkflowApi reference](https://github.com/Dockpipe-Industries/dockpipe/tree/3122949bc76583e7c7daa002a9803640e28a1244/src/lib/sdk/workflowapi/pipelang/tests/discovery/fixtures/v1)
matches the direct REST response. Compared with `1aaf129c`, the app start
schema adds `profile_argv_sha256` and the workflow start schema adds
`binding_grant`. The workflow prepare and start descriptions explain how
installed CLI arguments bind to approval. The other 126 tools are unchanged.

For this capture, the runtime served an empty, private workspace with
submitted workflows and CLI invocations enabled. Use the inventory branch of
[RuntimeConfiguration](../workflows/acceptance/native-mcp-fixture/src/runtime/RuntimeConfiguration.pipe)
with a fresh scoped state path outside that workspace. Keep the operator
credential separate. Fetch the capability list directly from REST and never
derive expected descriptions or schemas from adapter output.

The replay checks unique names across pages and rejects missing or
additional tools. Object member order is insignificant. Array order,
values, types and omitted fields are observable. Each descriptor must
round-trip through bounded JSON rendering. Before the original checksum
map was retired, all 129 reviewed entries reproduced its SHA-256 values
using compact sorted-key JSON with ASCII escapes. Both delivery modes
passed both comparisons on OpenSSL and Rustls.

Record the producer revision, profile and readable field changes when
reviewing a fixture update. SDK upgrades and normal test runs must never
refresh the reference. Smaller profiles have different inventories.

## Authenticated lifecycle responses

[The lifecycle fixture](lifecycle.v1.json) contains 33 request and response
pairs selected from the compatibility listener on MCP #16 at
`e5cde3f7bf3f44b325769c4c9a19808674eb5d1a`. The baseline used the PipeLang
credential candidate with the original C++ lifecycle dispatcher. Both
OpenSSL and Rustls returned the same values. Do not generate expectations
from the new PipeLang handler.

Each request targets `/mcp` after caller authentication. Fields in `headers`
override the JSON content type and the default Accept value
`application/json, text/event-stream`. The method, body and response bytes
are literal wire values so malformed JSON, repeated keys, numeric spelling,
an empty notification response and escaped IDs remain observable. An empty
`allow` means no Allow header. See the [validation guide](../docs/agents/validation.md)
for group counts and negative controls.
