# Security

Use GitHub's private vulnerability reporting where available. If this repository's
reporting endpoint is unavailable, contact a maintainer privately using
`[dockpipe-security]` in the subject. Keep credentials, private keys, access
tokens, and sensitive fixture data out of issues, pull requests, and CI output.

DockPipe enforces runtime access and operation approval. Keep caller and
operator credentials distinct, omit the operator credential from MCP clients,
and run the adapter on loopback with authenticated transport. Do not use
resource IDs as credentials. Keep build and promotion checks read-only until
an explicitly authorized publication job needs scoped write access.
