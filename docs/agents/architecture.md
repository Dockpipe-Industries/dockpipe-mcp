# Architecture

The MCP adapter owns protocol negotiation, tool schema presentation, and
translation between MCP and the versioned REST SDK. The SDK owns wire
contracts, request validation, HTTP transport, and version compatibility.
DockPipe's application services own approvals, authorization, and the lifecycle
of workflows, runs, and resource sessions. PipeServe owns TLS and HTTP dispatch.
Keep these responsibilities separate and place policy where the protected
resource is owned.

The initial extraction carries over DockPipe's existing PipeServe transition
host and compatibility contract. Start the standalone host with `--rest-only` to
qualify initialization-based Streamable HTTP clients against the DockPipe REST
API. The compatibility mode still serves the newer per-request protocol while
the adapter adds native support. Keep public tool names, response shapes, and
approval behavior covered by the shared contract.
