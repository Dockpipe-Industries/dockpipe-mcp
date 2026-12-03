# DockPipe REST SDK v1

The CMake package exports `Dockpipe::RestV1` and depends on libcurl. Consumers
can configure their own source with `find_package(DockpipeRest 1 CONFIG REQUIRED)`
and link that target. PipeServe, the MCP adapter, and DockPipe runtime source
are unnecessary to build the SDK.

The SDK connects to the versioned DockPipe REST API on loopback using the
supplied bearer credential. DockPipe authenticates and authorizes each request.
