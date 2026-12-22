# Security

Use [GitHub private vulnerability reporting](https://github.com/Dockpipe-Industries/dockpipe-mcp/security/advisories/new)
to send a report directly to the maintainers. If the form is unavailable,
contact a maintainer privately. Keep credentials, private keys,
access tokens, and sensitive fixture data out of reports, issues, pull requests, and CI output.

DockPipe enforces runtime access and operation approval. Keep caller and
operator credentials distinct, omit the operator credential from MCP clients,
and run the adapter on loopback with authenticated transport. Do not use
resource IDs as credentials. Keep build and promotion checks read-only until
an explicitly authorized publication job needs scoped write access.
