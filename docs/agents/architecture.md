# Architecture

The MCP adapter owns protocol negotiation, tool schema presentation, and
translation between MCP and the versioned REST SDK. The SDK owns wire
contracts, request validation, HTTP transport, and version compatibility.
DockPipe's application services own approvals, authorization, and the lifecycle
of workflows, runs, and resource sessions. PipeServe owns TLS and HTTP dispatch.
Keep these responsibilities separate and place policy where the protected
resource is owned.

The initial extraction carries over DockPipe's existing PipeServe transition
host and compatibility contract. The standalone host terminates both the
initialization and per-request Streamable HTTP protocols locally. It uses the
versioned SDK for runtime operations. Keep public tool names, response shapes,
and approval behavior covered by the shared contract.
