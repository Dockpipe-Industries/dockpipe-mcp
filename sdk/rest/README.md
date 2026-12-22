# DockPipe REST SDK v1

The CMake package exports `Dockpipe::RestV1` and requires libcurl 7.84 or newer
with the thread-safe global initialization feature. Construct the first client
during single-threaded startup. The SDK checks the loaded libcurl before
initializing it and releases its global reference at process shutdown.
Later clients may be constructed on worker threads. Consumers
can configure their own source with `find_package(DockpipeRest 1 CONFIG REQUIRED)`
and link that target. PipeServe, the MCP adapter, and DockPipe runtime source
are unnecessary to build the SDK.

The SDK connects to the versioned DockPipe REST API on loopback using the
supplied bearer credential. DockPipe authenticates and authorizes each request.
