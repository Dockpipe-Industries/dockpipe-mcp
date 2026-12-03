# Architecture

The MCP adapter owns protocol negotiation, tool schema presentation, and
translation between MCP and the versioned REST SDK. The SDK owns wire
contracts, request validation, HTTP transport, and version compatibility.
DockPipe's application services own approvals, authorization, and the lifecycle
of workflows, runs, and resource sessions. PipeServe owns TLS and HTTP dispatch.
Keep these responsibilities separate and place policy where the protected
resource is owned.

The initial extraction carries over DockPipe's existing PipeServe transition
host and compatibility contract. Its bounded Go MCP compatibility forwarding
remains until the standalone tool discovery and invocation path can use REST
throughout. Qualify the REST-only path against an independently running DockPipe
service before making the standalone host the default. Keep old public tool
names, shapes, and approval behavior covered by the shared contract.
