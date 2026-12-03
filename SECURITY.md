# Security

Use GitHub's private vulnerability reporting for this repository. Avoid
including credentials, private keys, access tokens, or sensitive fixture data
in a report, issue, pull request, or CI output.

DockPipe enforces runtime access and operation approval. Keep caller and
operator credentials distinct, omit the operator credential from MCP clients,
and run the adapter on loopback with authenticated transport. Do not use
resource IDs as credentials. Keep build and promotion checks read-only until
an explicitly authorized publication job needs scoped write access.
