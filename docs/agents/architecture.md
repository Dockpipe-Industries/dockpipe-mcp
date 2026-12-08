# Architecture

The MCP adapter owns protocol negotiation, tool schema presentation, and
translation between MCP and the versioned REST SDK. The SDK owns wire
contracts, request validation, HTTP transport, and version compatibility.
DockPipe's application services own approvals, authorization, and the lifecycle
of workflows, runs, and resource sessions. PipeServe owns TLS and HTTP dispatch.
Keep these responsibilities separate and place policy where the protected
resource is owned.

The standalone host authenticates the transport peer and caller on `/mcp`.
It terminates initialization-based and per-request Streamable HTTP locally.
The adapter's REST SDK uses the caller credential to access the loopback
runtime. Operators send approvals directly to that runtime. The adapter
acceptance fixtures own public MCP tool names, schemas, and response shapes.
