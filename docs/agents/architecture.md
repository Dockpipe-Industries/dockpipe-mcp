# Architecture

The MCP adapter owns protocol negotiation, tool schema presentation, and
translation between MCP and the versioned REST SDK. DockPipe.WorkflowApi
owns REST wire contracts, request validation and version compatibility.
It uses PipeServe.Client for outbound HTTP.
DockPipe's application services own approvals, authorization, and the lifecycle
of workflows, runs, and resource sessions. PipeServe owns TLS and HTTP dispatch.
Keep these responsibilities separate and place policy where the protected
resource is owned.

The standalone host authenticates the transport peer and caller on `/mcp`.
It terminates initialization-based and per-request Streamable HTTP locally.
The adapter's REST SDK uses the caller credential to access the loopback
runtime. Operators send approvals directly to that runtime. The adapter
acceptance fixtures own public MCP tool names, schemas, and response shapes.

## Migration and compatibility

PipeLang supplies the compiler, standard libraries, checked XML documentation
and package verification. PipeServe hosts the HTTP application and owns the
transport on both sides of a request. DockPipe.WorkflowApi owns the versioned
REST messages, response limits and error mapping for DockPipe operations.
MCP supplies the caller and remaining request budget, maps typed results to
tools, and owns negotiation, session state and pagination. Each request must
be authorized by DockPipe, even on a previously authenticated connection.

PipeServe rejects malformed HTTP, normalizes field names and rejects duplicate
headers. Its asynchronous host validates its TLS identity before binding.
The PipeLang application checks the bound loopback authority, optional HTTPS
Origin, exact MCP route and bearer credential in that order. Authentication
precedes method, media type, protocol and body handling.

The build stages the following sources in a fresh, flat directory for each
invocation. The managed PipeLang CLI selects the locked packages, verifies
the native provider and stages the executable and reviewed asset together.
The process entry receives an argument array and a shutdown token. Only the
explicit `--workflow-arguments` selector reads `DOCKPIPE_ARGS_JSON`.
Direct and packaged inputs pass through the same decoder. A version request
exits zero, a usage error exits two and a startup failure exits one.

| Source | Responsibility |
| --- | --- |
| `application/src` | Validates arguments, opens PipeServe, publishes readiness, maps calls and writes bounded replies. |
| `authentication/src` | Verifies the request credential with provider-backed digest comparison. |
| `protocol/src` and `protocol/named/src` | Negotiate versions, check sessions, metadata and encoded names and dispatch validated envelopes. |
| `discovery/paging/src` | Combines installed built-ins with the current caller's snapshot and binds each cursor to that response. |
| `src` | Supplies the shared operation model and bounded argument decoder. |

Use the installed JSON reader to extract opaque arguments from the validated
node. Preserve escapes, whitespace and numeric spellings. The legacy byte
scanner belongs to the compatibility path only. Keep open JSON documents
alive through response encoding. Never retry a failed submission through
another client. A lost reply can follow a committed operation.

The package-managed host runs the PipeLang application without a C++
dispatch fallback. The independent REST and route fixtures still exercise
the frozen compatibility code. The Linux x64 and ARM64 workflows restore one production
lock with their respective installed SDKs. PipeLang binds the package
publisher's SDK, project and lock to a verified host SDK. The adapter
cannot repair or override that binding. A failed restore stops the build.
Both providers must pass direct and installed qualification on both hosts.

The [four native jobs](https://github.com/Dockpipe-Industries/dockpipe-mcp/actions/runs/51113354477)
passed before removal of the transition listener and loopback dispatcher.
The legacy PipeServe adapter remains an input to the independent route
contract test. The installed application uses PipeServe.Host and the
DockPipe.WorkflowApi package.

### REST v1 consumer inventory

The native archive retains `include/dockpipe/rest/Client.hpp` and
`lib/libdockpipe_rest_v1.a`. The [link instructions](../../sdk/rest/README.md)
replace the former `DockpipeRest` package and `Dockpipe::RestV1` target.
The independent REST test links the same archive shipped to consumers.

On 2026-12-22 GitHub code searches for `DockpipeRest`, `Dockpipe::RestV1`
and `dockpipe_rest_v1` found only DockPipe MCP in Dockpipe-Industries.
A second check included the header path in build files, workflows and C++
sources at 431 distinct local and remote-tracking tips across DockPipe,
DockPipe Cloud, DockPipe MCP, DockPipe Packages, ForgePipe, Freeflight,
PipeLang, PipeLang Packages, PipeServe and PNP. Only MCP matched.
The MCP repository had no GitHub Releases. These checks cannot enumerate
external users of previously downloaded CI archives.
