# Core MCP tools

`core-tools.v1.json` records the built-in MCP tool descriptors from the Go host,
including its input and output schema. It covers the fixed versioned REST
routes. The standalone host combines those descriptors with the REST
capability registry published by the connected runtime.

Discovery filters optional command and environment-apply tools by probing
their REST routes. The tests compare the advertised availability and verify
that authorized discovery uses REST without a forwarded MCP request. Update
this contract with intentional wire changes and compare it with the Go baseline
during the migration.
